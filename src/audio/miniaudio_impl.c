// miniaudio decodes WAV, FLAC, and MP3 itself; stb_vorbis adds Ogg Vorbis. miniaudio enables its
// Vorbis decoder when it sees the stb_vorbis header first.
#define STB_VORBIS_HEADER_ONLY
#include <extras/stb_vorbis.c>

#define MINIAUDIO_IMPLEMENTATION
#include <miniaudio.h>

#undef STB_VORBIS_HEADER_ONLY
#include <extras/stb_vorbis.c>
