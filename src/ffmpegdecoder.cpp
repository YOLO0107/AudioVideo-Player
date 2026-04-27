//
// Created by Lenovo on 2026/2/5.
//

#include "ffmpegdecoder.h"

void FFmpegDecoder::parseRunnable(int idx) {
    std::cout << "Parse thread started";

    if (idx == 0) {
        startAudioThread();
        startVideoThread();
    }

}

// void FFmpegDecoder::startAudioThread() {
//     if (m_audioStreamNumber >= 0) {
//         m_mainAudioThread = std::make_unique<std::thread>(&FFmpegDecoder::audioParseRunnable, this);
//     }
// }
//
// void FFmpegDecoder::startVideoThread() {
//     if (m_videoStreamNumber >= 0) {
//         m_mainVideoThread = std::make_unique<std::thread>(&FFmpegDecoder::videoParseRunnable, this);
//     }
// }

