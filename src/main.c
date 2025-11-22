#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <unistd.h>
#include <libavformat/avformat.h>
#include <libavcodec/avcodec.h>
#include <libswscale/swscale.h>
#include <libavutil/imgutils.h>
#include <libavutil/frame.h>

#define ASCII_SCALE_X 5
#define ASCII_SCALE_Y 16

const char ASCII_CHARS[] = " .:-=+*#%%@";

void print_ascii_frame(AVFrame *pFrame, int width, int height) {
    for (int j = 0; j < height; j += ASCII_SCALE_Y) {
        for (int i = 0; i < width; i += ASCII_SCALE_X) {
            uint8_t *pixel = pFrame->data[0] + j * pFrame->linesize[0] + i * 3;
            uint8_t b = pixel[0];
            uint8_t g = pixel[1];
            uint8_t r = pixel[2];
            float grayscale = (r + g + b) / 3.0f;
            int ascii_index = (int)((grayscale / 255.0f) * (sizeof(ASCII_CHARS) - 2));
            putchar(ASCII_CHARS[ascii_index]);
        }
        putchar('\n');
    }
}

int main(int argc, char *argv[]) {
    if (argc < 2) {
        fprintf(stderr, "Error: Please provide a video file name as an argument.\n");
        return -1;
    }

    AVFormatContext *pFormatCtx = NULL;
    if (avformat_open_input(&pFormatCtx, argv[1], NULL, NULL) != 0) {
        fprintf(stderr, "Error: Could not open video file '%s'\n", argv[1]);
        return -1;
    }

    if (avformat_find_stream_info(pFormatCtx, NULL) < 0) {
        fprintf(stderr, "Error: Could not find stream information in file '%s'\n", argv[1]);
        avformat_close_input(&pFormatCtx);
        return -1;
    }

    int videoStream = -1;
    for (int i = 0; i < (int)pFormatCtx->nb_streams; i++) {
        if (pFormatCtx->streams[i]->codecpar->codec_type == AVMEDIA_TYPE_VIDEO) {
            videoStream = i;
            break;
        }
    }

    if (videoStream == -1) {
        fprintf(stderr, "Error: Could not find a video stream in file '%s'\n", argv[1]);
        avformat_close_input(&pFormatCtx);
        return -1;
    }

    AVRational frame_rate = pFormatCtx->streams[videoStream]->r_frame_rate;
    double fps = av_q2d(frame_rate);
    if (fps <= 0.0) {
        fprintf(stderr, "Warning: Invalid FPS value (%.2f), defaulting to 25 fps\n", fps);
        fps = 25.0;
    }
    long frame_delay_us = (long)(1000000.0 / fps);

    const AVCodec *pCodec = avcodec_find_decoder(pFormatCtx->streams[videoStream]->codecpar->codec_id);
    if (!pCodec) {
        fprintf(stderr, "Error: Unsupported codec for video stream in file '%s'\n", argv[1]);
        avformat_close_input(&pFormatCtx);
        return -1;
    }

    AVCodecContext *pCodecCtx = avcodec_alloc_context3(pCodec);
    if (!pCodecCtx) {
        fprintf(stderr, "Error: Could not allocate codec context\n");
        avformat_close_input(&pFormatCtx);
        return -1;
    }

    if (avcodec_parameters_to_context(pCodecCtx, pFormatCtx->streams[videoStream]->codecpar) < 0) {
        fprintf(stderr, "Error: Could not copy codec parameters to context\n");
        avcodec_free_context(&pCodecCtx);
        avformat_close_input(&pFormatCtx);
        return -1;
    }

    if (avcodec_open2(pCodecCtx, pCodec, NULL) < 0) {
        fprintf(stderr, "Error: Could not open codec\n");
        avcodec_free_context(&pCodecCtx);
        avformat_close_input(&pFormatCtx);
        return -1;
    }

    AVFrame *pFrame = av_frame_alloc();
    AVFrame *pFrameBGR = av_frame_alloc();
    if (!pFrame || !pFrameBGR) {
        fprintf(stderr, "Error: Could not allocate AVFrame\n");
        av_frame_free(&pFrame);
        av_frame_free(&pFrameBGR);
        avcodec_free_context(&pCodecCtx);
        avformat_close_input(&pFormatCtx);
        return -1;
    }

    int numBytes = av_image_get_buffer_size(AV_PIX_FMT_BGR24, pCodecCtx->width, pCodecCtx->height, 1);
    uint8_t *buffer = (uint8_t *)av_malloc(numBytes * sizeof(uint8_t));
    if (!buffer) {
        fprintf(stderr, "Error: Could not allocate buffer memory\n");
        av_frame_free(&pFrame);
        av_frame_free(&pFrameBGR);
        avcodec_free_context(&pCodecCtx);
        avformat_close_input(&pFormatCtx);
        return -1;
    }

    av_image_fill_arrays(pFrameBGR->data, pFrameBGR->linesize, buffer, AV_PIX_FMT_BGR24, pCodecCtx->width, pCodecCtx->height, 1);

    struct SwsContext *sws_ctx = sws_getContext(
        pCodecCtx->width, pCodecCtx->height, pCodecCtx->pix_fmt,
        pCodecCtx->width, pCodecCtx->height, AV_PIX_FMT_BGR24,
        SWS_BILINEAR, NULL, NULL, NULL
    );

    if (!sws_ctx) {
        fprintf(stderr, "Error: Could not initialize the conversion context\n");
        av_free(buffer);
        av_frame_free(&pFrame);
        av_frame_free(&pFrameBGR);
        avcodec_free_context(&pCodecCtx);
        avformat_close_input(&pFormatCtx);
        return -1;
    }

    AVPacket packet;
    while (av_read_frame(pFormatCtx, &packet) >= 0) {
        if (packet.stream_index == videoStream) {
            if (avcodec_send_packet(pCodecCtx, &packet) < 0) {
                fprintf(stderr, "Warning: Error sending packet for decoding\n");
                av_packet_unref(&packet);
                continue;
            }

            while (avcodec_receive_frame(pCodecCtx, pFrame) == 0) {
                sws_scale(sws_ctx, (uint8_t const *const *)pFrame->data, pFrame->linesize, 0, pCodecCtx->height, pFrameBGR->data, pFrameBGR->linesize);

                printf("\033[2J\033[H");  // Clear screen and move cursor home
                print_ascii_frame(pFrameBGR, pCodecCtx->width, pCodecCtx->height);
                fflush(stdout);

                usleep(frame_delay_us);
            }
        }
        av_packet_unref(&packet);
    }

    // Cleanup
    sws_freeContext(sws_ctx);
    av_free(buffer);
    av_frame_free(&pFrameBGR);
    av_frame_free(&pFrame);
    avcodec_free_context(&pCodecCtx);
    avformat_close_input(&pFormatCtx);

    return 0;
}
