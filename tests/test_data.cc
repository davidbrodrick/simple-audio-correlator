#include <IntegPeriod.h>
#include <RFI.h>
#include <TimeCoord.h>
#include <cassert>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <unistd.h>

static void testIntegration()
{
  IntegPeriod samples[3];
  samples[0].power1 = 2;
  samples[1].power1 = 4;
  samples[1].timeStamp = 10;
  samples[2].power1 = 6;
  samples[2].timeStamp = 1000000000000LL;

  IntegPeriod *result = nullptr;
  int count = 0;
  IntegPeriod::integrate(result, count, nullptr, 0, 10);
  assert(!result && count == 0);
  IntegPeriod::integrate(result, count, samples, 1, 0);
  assert(!result && count == 0);
  cleanData(result, count, samples, 1);
  assert(count == 1 && result[0].timeStamp == 0 && result[0].power1 == 2);
  delete[] result;

  //The right endpoint is inclusive. Skip the empty bins between observations.
  IntegPeriod::integrate(result, count, samples, 3, 10);
  assert(count == 2 && result[0].timeStamp == 0 && result[0].power1 == 3);
  assert(result[1].timeStamp == samples[2].timeStamp - 10 && result[1].power1 == 6);
  delete[] result;

  samples[0].RFI = true;
  IntegPeriod::integrate(result, count, samples, 1, 10);
  assert(count == 0 && !result);
  assert(IntegPeriod::purgeFlagged(result, count, samples, 1) == 1);
  assert(count == 0 && !result);
}

static void testTimes()
{
  IntegPeriod sample;
  sample.timeStamp = 10;
  assert(sample < 11 && sample <= 11 && sample <= 10 && !(sample < 10));
  assert(sample > 9 && sample >= 9 && sample >= 10 && !(sample > 10));
  timegen_t a[] = {1, 12}, b[] = {2, 11};
  assert(matchTimes(0, a, 2, b, 2) == 0);
  assert(matchTimes(1, a, 2, b, 2) == 1);
  assert(parseTime("9:12") == parseTime("9.2"));
  assert(parseTime("9:") == -1 && parseTime("9:00h") == -1);
  auto lst = Abs2LST(0, -PI);
  assert(lst >= 0 && lst < 86400000000LL);
}

static void testRecording()
{
  IntegPeriod original;
  original.audioLen = 2;
  original.rawAudio = new audio_t[4]{1, -1, 2, -2};
  IntegPeriod copy(original);
  copy = copy;
  original.keepOnly(false, false, false);
  assert(original.audioLen == 0 && copy.audioLen == 2 && copy.rawAudio[1] == -1);

  char filename[] = "/tmp/sac-wave-XXXXXX";
  int fd = mkstemp(filename);
  assert(fd >= 0);
  close(fd);
  bool written = IntegPeriod::writeWAVE(&copy, 1, 8000, filename);
  std::ifstream file(filename, std::ios::binary);
  unlink(filename);
  std::string contents((std::istreambuf_iterator<char>(file)), {});
  const char expected[] =
    "RIFF\x2c\0\0\0WAVEfmt \x10\0\0\0\1\0\2\0"
    "\x40\x1f\0\0\0\x7d\0\0\4\0\x10\0"
    "data\10\0\0\0\1\0\xff\xff\2\0\xfe\xff";
  assert(written && contents == std::string(expected, sizeof(expected)-1));
}

int main()
{
  testIntegration();
  testTimes();
  testRecording();
}
