#ifndef KDC_AUDIO_DECODER_H
#define KDC_AUDIO_DECODER_H

/* One Ogg Vorbis, FLAC or WAV file as 16-bit stereo samples. */

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

typedef struct KdcDecoder KdcDecoder;

/* fopen for reading; `path` is UTF-8 on every system. */
FILE *KdcOpenAudioFile(const char *path);

/* By the ending of the name: .ogg, .flac or .wav. NULL if it is none of these, is broken, or
 * has other than one or two channels. */
KdcDecoder *KdcDecoderOpen(const char *path);
void KdcDecoderClose(KdcDecoder *decoder);

int KdcDecoderRate(const KdcDecoder *decoder);
int64_t KdcDecoderLength(const KdcDecoder *decoder);     /* in frames */
/* LOOPSTART with LOOPEND or LOOPLENGTH from the comments of an Ogg or FLAC file. */
bool KdcDecoderLoop(const KdcDecoder *decoder, int64_t *start, int64_t *end);

/* Returns the frames read, less than asked only at the end or an error. */
int KdcDecoderRead(KdcDecoder *decoder, int16_t *stereo, int frames);
/* The next read starts exactly at this frame. */
bool KdcDecoderSeek(KdcDecoder *decoder, int64_t frame);

#endif
