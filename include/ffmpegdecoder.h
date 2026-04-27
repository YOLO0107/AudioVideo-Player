//
// Created by Lenovo on 2026/2/3.
//

#ifndef FFMPEGDECODER_H
#define FFMPEGDECODER_H
#include <memory>
#include <thread>
#include <iostream>

class FFmpegDecoder
{
public:
    FFmpegDecoder();
    ~FFmpegDecoder();


private:
    // 线程
    void parseRunnable(int idx);
    void audioParseRunnable();
    void videoParseRunnable();
    void displayRunnable();

    void startAudioThread();
    void startVideoThread();

    std::unique_ptr<std::thread> m_mainAudioThread;
    std::unique_ptr<std::thread> m_mainVideoThread;
    std::unique_ptr<std::thread> m_mainDisplayThread;

    // std::thread::atomic<int> m_audioStreamNumber;
    // std::thread::atomic<int> m_videoStreamNumber;
};

#endif //FFMPEGDECODER_H
