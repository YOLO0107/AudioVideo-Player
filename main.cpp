#include <memory>
#include <thread>
#include <vector>

extern "C" {
#include <libavformat/avformat.h>
#include <libavcodec/avcodec.h>
#include <libswscale/swscale.h>
#include <libavutil/imgutils.h>
#include <libswresample/swresample.h>
}

#include <iostream>
#include <SDL3/SDL.h>
using namespace std;

SDL_Event event;

// 播放
void displayFrame(SDL_Renderer *renderer,
                  SDL_Texture *texture,
                  AVFrame *pFrame) {
    SDL_UpdateYUVTexture(
        texture,
        NULL,
        pFrame->data[0], pFrame->linesize[0],
        pFrame->data[1], pFrame->linesize[1],
        pFrame->data[2], pFrame->linesize[2]
    );

    SDL_RenderClear(renderer);

    SDL_RenderTexture(renderer, texture, NULL, NULL);

    SDL_RenderPresent(renderer);
}

// 解码
void parseRunnable(AVFormatContext *pFormatCtx, int windowWidth, int windowHeight) {
    // SDL初始化
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO)) {
        SDL_Log("Couldn't initialize SDL: %s", SDL_GetError());
        abort();
    }

    // 创建窗口和渲染器等
    SDL_Window *window = NULL;
    SDL_Renderer *renderer = NULL;
    SDL_Texture *texture = NULL;
    SDL_Surface *surface = NULL;

    if (!SDL_CreateWindowAndRenderer("FFmpeg + SDL3 Player", windowWidth, windowHeight, SDL_WINDOW_RESIZABLE, &window,
                                     &renderer)) {
        SDL_Log("Couldn't create window/renderer: %s", SDL_GetError());
        abort();
    }

    texture = SDL_CreateTexture(
        renderer,
        SDL_PIXELFORMAT_IYUV,
        SDL_TEXTUREACCESS_STREAMING,
        windowWidth,
        windowHeight);
    if (!texture) {
        SDL_Log("Couldn't create texture: %s", SDL_GetError());
        abort();
    }


    // 分配解码器
    const AVCodec *pVideoCodec = avcodec_find_decoder(AV_CODEC_ID_H264);
    AVCodecContext *pVideoCodecCtx = avcodec_alloc_context3(pVideoCodec);
    avcodec_parameters_to_context(pVideoCodecCtx, pFormatCtx->streams[0]->codecpar);
    avcodec_open2(pVideoCodecCtx, pVideoCodec, NULL);
    const AVCodec *pAudioCodec = avcodec_find_decoder(AV_CODEC_ID_AAC);
    AVCodecContext *pAudioCodecCtx = avcodec_alloc_context3(pAudioCodec);
    avcodec_parameters_to_context(pAudioCodecCtx, pFormatCtx->streams[1]->codecpar);
    avcodec_open2(pAudioCodecCtx, pAudioCodec, NULL);

    // 创建音频流
    SDL_AudioStream *stream = NULL;

    // 创建音频重采样器
    SwrContext *swr = NULL;
    if (swr_alloc_set_opts2(
            &swr,
            &pAudioCodecCtx->ch_layout,
            AV_SAMPLE_FMT_S16,
            pAudioCodecCtx->sample_rate,
            &pAudioCodecCtx->ch_layout,
            pAudioCodecCtx->sample_fmt,
            pAudioCodecCtx->sample_rate,
            0,
            nullptr) < 0
    ) {
        SDL_Log("Failed to initialize SwrContext");
        abort();
    }
    swr_init(swr);

    SDL_AudioSpec spec;
    spec.freq = pAudioCodecCtx->sample_rate;
    spec.format = SDL_AUDIO_S16;
    spec.channels = pAudioCodecCtx->ch_layout.nb_channels;

    stream = SDL_OpenAudioDeviceStream(
        SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK,
        &spec,
        nullptr,
        nullptr);

    SDL_ResumeAudioStreamDevice(stream);

    // 开始解复用
    AVPacket *pPacket = av_packet_alloc();
    AVFrame *pFrame = av_frame_alloc();

    bool running = true;
    bool is_firstFrame = true;
    auto videoTimeBase = pFormatCtx->streams[0]->time_base;
    std::chrono::steady_clock::time_point videoStartClock;
    while (av_read_frame(pFormatCtx, pPacket) >= 0 && running) {
        while (SDL_PollEvent(&event)) {
            if (event.type == SDL_EVENT_QUIT) { running = false; }
        }
        // 视频帧
        if (pPacket->stream_index == 0) {
            if (avcodec_send_packet(pVideoCodecCtx, pPacket) == 0) {
                while (avcodec_receive_frame(pVideoCodecCtx, pFrame) == 0) {
                    // 同步
                    double pts = pFrame->best_effort_timestamp * av_q2d(videoTimeBase);
                    auto pts_duration = std::chrono::duration_cast<std::chrono::steady_clock::duration>(
                        std::chrono::duration<double>(pts));
                    if (is_firstFrame) {
                        // 如果是第一帧，记录下videoStartClock
                        videoStartClock = std::chrono::steady_clock::now() - pts_duration;
                        is_firstFrame = false;
                    }
                    auto delay = videoStartClock + pts_duration - std::chrono::steady_clock::now();
                    if (delay < std::chrono::steady_clock::duration::zero()) {
                        // 如果delay<0
                        //稍微过期（50ms内）能接受
                        if (delay > -std::chrono::milliseconds(50)) {
                            displayFrame(renderer, texture, pFrame);
                        }
                        continue;
                    }
                    //如果delay>0.1s, 等待0.1s
                    if (delay > std::chrono::milliseconds(100)) {
                        std::this_thread::sleep_for(std::chrono::milliseconds(100));
                    }
                    //如果0.05s<delay<0.1s,等待delay
                    else if (delay > std::chrono::milliseconds(50)) {
                        std::this_thread::sleep_for(delay);
                    }
                    displayFrame(renderer, texture, pFrame);
                }
            }
        }
        // 音频帧
        if (pPacket->stream_index == 1) {
            if (avcodec_send_packet(pAudioCodecCtx, pPacket) == 0) {
                while (avcodec_receive_frame(pAudioCodecCtx, pFrame) == 0) {
                    // cout << "Audio format is planner: " << av_sample_fmt_is_planar((AVSampleFormat)pFrame->format) << endl;
                    // 播放

                    // 1. 计算重采样后样本数
                    int dst_nb_samples = av_rescale_rnd(
                        swr_get_delay(swr, pAudioCodecCtx->sample_rate) + pFrame->nb_samples,
                        pAudioCodecCtx->sample_rate,
                        pAudioCodecCtx->sample_rate,
                        AV_ROUND_UP
                    );

                    // 2. 分配输出 buffer（packed）
                    uint8_t *out_buf = nullptr;
                    int out_linesize = 0;

                    av_samples_alloc(
                        &out_buf,
                        &out_linesize,
                        pAudioCodecCtx->ch_layout.nb_channels,
                        dst_nb_samples,
                        AV_SAMPLE_FMT_S16,
                        0
                    );

                    // 3. 重采样（planar → packed）
                    int samples = swr_convert(
                        swr,
                        &out_buf,
                        dst_nb_samples,
                        (const uint8_t **) pFrame->data,
                        pFrame->nb_samples
                    );

                    // 4. 计算 PCM 字节数
                    int out_size = av_samples_get_buffer_size(
                        nullptr,
                        pAudioCodecCtx->ch_layout.nb_channels,
                        samples,
                        AV_SAMPLE_FMT_S16,
                        1
                    );

                    // 5. 推送给 SDL 播放
                    SDL_PutAudioStreamData(stream, out_buf, out_size);

                    av_freep(&out_buf);
                }
            }
        }
        av_packet_unref(pPacket);
    }
}

int main() {
    char *filename = "material/cc.mp4";
    char *savefilename = "output/cc_out";
    string outfilename = "output/cc_out";

    AVFormatContext *pFormatCtx = NULL;
    if (avformat_open_input(&pFormatCtx, filename, NULL, NULL) < 0) {
        cout << "ERROR: Faild to open file " << filename << endl;
        abort();
    }

    int windowWidth = -1;
    int windowHeight = -1;

    for (int i = 0; i < pFormatCtx->nb_streams; i++) {
        AVStream *pLocalStream = pFormatCtx->streams[i];
        AVCodecParameters *pLocalCodecParameters = pLocalStream->codecpar;
        cout << "Codec type:" << pLocalCodecParameters->codec_type << endl;
        const AVCodec *pLocalCodec = avcodec_find_decoder(pLocalCodecParameters->codec_id);
        if (pLocalCodecParameters->codec_type == AVMEDIA_TYPE_VIDEO) {
            cout << "Vedio codec: resolution " << pLocalCodecParameters->width << "x" << pLocalCodecParameters->height
                    << endl;
            windowWidth = pLocalCodecParameters->width;
            windowHeight = pLocalCodecParameters->height;
        } else if (pLocalCodecParameters->codec_type == AVMEDIA_TYPE_AUDIO) {
            cout << "Audio codec: sample rate " << pLocalCodecParameters->sample_rate << endl;
        }
        double fps = av_q2d(pLocalStream->avg_frame_rate);
        double real_fps = av_q2d(pLocalStream->r_frame_rate);
        double timebase = av_q2d(pLocalStream->time_base);
        printf("\tCodec %s ID %d \n", pLocalCodec->long_name, pLocalCodec->id);
        printf("\tfps: %.2f real fps: %.2f time base: %.6f\n",
               fps, real_fps, timebase);
    }

    parseRunnable(pFormatCtx, windowWidth, windowHeight);

    return 0;
}
