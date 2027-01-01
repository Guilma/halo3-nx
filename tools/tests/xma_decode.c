// Decodes the frames of xma_decode.py with FFmpeg, as rex::kernel::XMAContext does, and times it.
//   cc -O2 xma_decode.c -I<FFmpeg> libavcodec.a libavutil.a -lm -lpthread
//   xma_decode sounds.xma [sounds.pcm or - [turns]]
#define _GNU_SOURCE
#include <libavcodec/avcodec.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static double Now(void) {
  struct timespec t;
  clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &t);
  return t.tv_sec + t.tv_nsec * 1e-9;
}

int main(int argc, char** argv) {
  FILE* in = argc > 1 ? fopen(argv[1], "rb") : NULL;
  FILE* out = argc > 2 && strcmp(argv[2], "-") ? fopen(argv[2], "wb") : NULL;
  const int turns = argc > 3 ? atoi(argv[3]) : 1;
  if (!in) return 2;
  av_log_set_level(AV_LOG_QUIET);
  const AVCodec* codec = avcodec_find_decoder(AV_CODEC_ID_XMAFRAMES);
  AVPacket* packet = av_packet_alloc();
  packet->buf = av_buffer_alloc(128 * 1024);
  AVFrame* frame = av_frame_alloc();
  long frames = 0, decoded = 0;
  double spent = 0;
  for (int turn = 0; turn < turns; ++turn) {
    AVCodecContext* context = NULL;
    unsigned h[4];  // rate, channels, a new sound, bytes
    rewind(in);
    while (fread(h, sizeof(h), 1, in) == 1) {
      static unsigned char bytes[8192 + AV_INPUT_BUFFER_PADDING_SIZE];
      memset(bytes, 0, sizeof(bytes));
      if (h[3] > 8192 || fread(bytes, 1, h[3], in) != h[3]) return 3;
      if (!context || h[2]) {
        avcodec_free_context(&context);
        context = avcodec_alloc_context3(codec);
        context->sample_rate = h[0];
        context->channels = h[1];
        context->flags2 |= AV_CODEC_FLAG2_SKIP_MANUAL;
        if (avcodec_open2(context, codec, NULL) < 0) return 4;
      }
      packet->data = bytes;
      packet->size = h[3];
      const double start = Now();
      int code = avcodec_send_packet(context, packet);
      if (code >= 0) code = avcodec_receive_frame(context, frame);
      spent += Now() - start;
      ++frames;
      decoded += code >= 0;
      if (turn || !out) continue;
      fwrite(&code, sizeof(code), 1, out);
      for (unsigned c = 0; code >= 0 && c < h[1]; ++c) {
        for (int i = 0; i < frame->nb_samples; ++i) {
          const short sample = lrintf(fminf(fmaxf(((const float*)frame->data[c])[i] * 32767.0f, -32768.0f), 32767.0f));
          fwrite(&sample, sizeof(sample), 1, out);
        }
      }
    }
    avcodec_free_context(&context);
  }
  printf("%ld frames, %ld decoded, %.2f us a frame\n", frames / turns, decoded / turns, 1e6 * spent / frames);
  return out && fclose(out);
}
