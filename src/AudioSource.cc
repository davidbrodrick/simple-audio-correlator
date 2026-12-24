//
// Copyright (C) David Brodrick, 2002
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, version 2.
//

#include <AudioSource.h>
#include <TimeCoord.h>
#include <algorithm>
#include <cerrno>
#include <chrono>
#include <iostream>
#include <memory>
#include <thread>

AudioSource::AudioSource(const char *device, Buf<IntegPeriod*> *buf,
                         int rate, int integrationMs)
  : itsOutputBuf(buf), itsPCM(nullptr), itsPeriodFrames(0),
    itsSampRate(rate), itsIntegPeriod(integrationMs), itsFrames(0)
{
  if (device) {
    int err = snd_pcm_open(&itsPCM, device, SND_PCM_STREAM_CAPTURE,
                           SND_PCM_NONBLOCK);
    if (err < 0) {
      cerr << "Cannot open ALSA capture device '" << device << "': "
           << snd_strerror(err) << endl;
      return;
    }
    err = configure();
    if (err < 0) {
      cerr << "Cannot configure ALSA device '" << device
           << "' for stereo S16_LE capture at " << rate << " Hz: "
           << snd_strerror(err) << endl;
      return;
    }
  }

  // ALSA counts frames, each containing one sample from each receiver.
  itsFrames = static_cast<long long>(itsSampRate) * itsIntegPeriod / 1000;
}

AudioSource::~AudioSource()
{
  stop();
  if (itsPCM) snd_pcm_close(itsPCM);
}

int AudioSource::configure()
{
  snd_pcm_hw_params_t *params;
  snd_pcm_hw_params_alloca(&params);
  int err = snd_pcm_hw_params_any(itsPCM, params);
  if (err < 0) return err;
  err = snd_pcm_hw_params_set_access(itsPCM, params, SND_PCM_ACCESS_RW_INTERLEAVED);
  if (err < 0) return err;
  err = snd_pcm_hw_params_set_format(itsPCM, params, SND_PCM_FORMAT_S16_LE);
  if (err < 0) return err;
  err = snd_pcm_hw_params_set_channels(itsPCM, params, 2);
  if (err < 0) return err;
  err = snd_pcm_hw_params_set_rate_near(itsPCM, params, &itsSampRate, nullptr);
  if (err < 0) return err;

  // Drain the device regularly, even for multi-second integrations.
  unsigned int periodUs = std::min(itsIntegPeriod, 10) * 1000;
  unsigned int bufferUs = 200000;
  err = snd_pcm_hw_params_set_period_time_near(itsPCM, params, &periodUs, nullptr);
  if (err < 0) return err;
  err = snd_pcm_hw_params_set_buffer_time_near(itsPCM, params, &bufferUs, nullptr);
  if (err < 0) return err;
  err = snd_pcm_hw_params(itsPCM, params);
  if (err < 0) return err;
  return snd_pcm_hw_params_get_period_size(params, &itsPeriodFrames, nullptr);
}

bool AudioSource::readFrames(audio_t *samples, snd_pcm_uframes_t frames,
                             long long &start)
{
  start = getAbs();
  snd_pcm_uframes_t done = 0;
  while (itsKeepRunning && done < frames) {
    snd_pcm_uframes_t chunk = std::min(frames - done, itsPeriodFrames);
    snd_pcm_sframes_t n = snd_pcm_readi(itsPCM, samples + 2 * done, chunk);
    if (n > 0) {
      done += n;
      continue;
    }
    if (n == -EAGAIN || n == 0) {
      // Use a bounded wait so stop() can join even if capture stalls.
      n = snd_pcm_wait(itsPCM, 200);
      if (n >= 0) continue;
    }
    if (n == -EINTR) continue;

    int err = snd_pcm_recover(itsPCM, n, 1);
    if (err < 0) {
      cerr << "ALSA capture failed on " << snd_pcm_name(itsPCM) << ": "
           << snd_strerror(err) << endl;
      return false;
    }
    // Never correlate samples on opposite sides of a gap in capture.
    cerr << "ALSA capture interrupted (" << snd_strerror(n)
         << "), restarting integration" << endl;
    done = 0;
    start = getAbs();
  }
  return done == frames;
}

void AudioSource::run()
{
  if (!isValid()) return;

  if (itsPCM) {
    // Discard the first frames while the sound card settles.
    const int warmupFrames = 2560;
    audio_t warmup[2 * warmupFrames];
    long long start;
    if (!readFrames(warmup, warmupFrames, start)) return;
  }

  while (itsKeepRunning) {
    unique_ptr<IntegPeriod> period(new IntegPeriod);
    period->audioLen = itsFrames;
    period->rawAudio = new audio_t[getBlockLen()]();
    if (itsPCM) {
      if (!readFrames(period->rawAudio, itsFrames, period->timeStamp)) return;
    } else {
      period->timeStamp = getAbs();
      this_thread::sleep_for(chrono::milliseconds(itsIntegPeriod));
    }
    if (!itsKeepRunning) return;

    itsOutputBuf->put(period.release());
    cout << "." << flush;
  }
}
