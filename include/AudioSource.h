//
// Copyright (C) David Brodrick, 2002
// Copyright (C) CSIRO Australia Telescope National Facility
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, version 2.
//

#ifndef _AUDIOSOURCE_HDR_
#define _AUDIOSOURCE_HDR_

#include <ThreadedObject.h>
#include <Buf.h>
#include <IntegPeriod.h>
#include <alsa/asoundlib.h>

// Capture one stereo integration at a time for the processing thread.
class AudioSource : public ThreadedObject {
public:
  // A null device pointer simulates capture with silence.
  AudioSource(const char *device, Buf<IntegPeriod*> *buf,
              int rate = 8000, int integrationMs = 1000);
  ~AudioSource() override;

  bool isValid() const { return itsFrames > 0; }
  int getSampRate() const { return itsSampRate; }
  // Total number of interleaved samples, two per ALSA frame.
  int getBlockLen() const { return 2 * itsFrames; }

private:
  void run() override;
  int configure();
  bool readFrames(audio_t *samples, snd_pcm_uframes_t frames, long long &start);

  Buf<IntegPeriod*> *itsOutputBuf;
  snd_pcm_t *itsPCM;
  snd_pcm_uframes_t itsPeriodFrames;
  unsigned int itsSampRate;
  int itsIntegPeriod;
  int itsFrames;
};

#endif
