//
// Copyright (C) David Brodrick
// Copyright (C) CSIRO Australia Telescope National Facility
// Copyright (C) Swinburne University of Technology
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, version 2.
//
// $Id:  $

#include <TimeCoord.h>
#include <SolarFlare.h>
#include <PlotArea.h>
#include <iostream>
#include <stdlib.h>
#include <sstream>
#include <vector>
#include <iomanip>
#include <time.h>
#include <sys/time.h>
#include <math.h>

using namespace::std;

int _numflares = 0; //Number of solar flares being processed
SolarFlare *_flares = NULL; //Pointers to the data from each file
char **_flarenames = NULL;

//Print a usage message and exit
void usage();
//Parse the config file and load raw data for this flare
void loadFlare(int num);

/////////////////////////////////////////////////////////////////
int main (int argc, char *argv[])
{
  if (argc<2) usage();
  PlotArea::setPopulation(3);

  _numflares = argc-1;
  _flares = new SolarFlare[_numflares];
  _flarenames = new char*[_numflares];
  for (int i=1; i<argc; i++) {
    _flarenames[i-1] = argv[i];
    loadFlare(i-1);
    // Keep the last plot visible after this batch exits.
    bool ok = i == argc-1 ? PlotArea::render("", "", false, "sacriometer") : PlotArea::update("sacriometer");
    if (!ok) return 1;
  }

  return 0;
}


// Both calibration sections give a count followed by one pair per line.
static vector<timegen_t> readCalibrationTimes(istream &file)
{
  string line;
  int count;
  if (!getline(file, line) || !(istringstream(line) >> count) || count<=0) {
    cerr << "ERROR reading number of calibration time pairs\n";
    exit(1);
  }
  vector<timegen_t> times;
  for (int i=0; i<count; ++i) {
    string start, end;
    if (!getline(file, line) || !(istringstream(line) >> start >> end)) {
      cerr << "ERROR reading calibration time pair " << i+1 << endl;
      exit(1);
    }
    timegen_t first = parseTime(start), last = parseTime(end);
    if (first<0 || last<0) {
      cerr << "Invalid calibration times " << start << " " << end << endl;
      exit(1);
    }
    times.push_back(first);
    times.push_back(last);
  }
  return times;
}


//////////////////////////////////////////////////////////////////
//Parse the config file and load raw data for this flare
void loadFlare(int num)
{
  ifstream tfile(_flarenames[num], ios::in);
  if (!tfile.good()) {
    cerr << "ERROR opening " << _flarenames[num] << endl;
    exit(1);
  }

  char line[1001];
  line[1000] = '\0';
  tfile.getline(line, 1000);
  istringstream l(line);
  float lat, lon;
  if (!(l >> lon >> lat) || lon>180.0 || lon<-180.0 || lat<-90 || lat>90) {
    cerr << "ERROR reading site location\n";
    exit(1);
  }
  lon=PI*lon/180.0;
  lat=PI*lat/180.0;
  _flares[num].setSite(lon, lat);

  tfile.getline(line, 1000);
  string radiometer_file = string(line);
  int channel = 1;
  tfile.getline(line, 1000);
  if (line[0]=='1') {
    channel = 1;
  } else if (line[0]=='2') {
    channel = 2;
  } else {
    cerr << "ERROR reading radiometer channel\n";
    exit(1);
  }
  tfile.getline(line, 1000);
  istringstream q1(line);
  float noise = 0.0;
  if (!(q1 >> noise)) {
    cerr << "ERROR reading radiometer noise\n";
    exit(1);
  }
  if (!_flares[num].loadRadiometer(radiometer_file, channel, noise)) {
    cerr << "ERROR reading radiometer data file \"" << radiometer_file << "\"\n";
    exit(1);
  }

  tfile.getline(line, 1000);
  string reference_file = string(line);
  tfile.getline(line, 1000);
  if (line[0]=='1') {
    channel = 1;
  } else if (line[0]=='2') {
    channel = 2;
  } else {
    cerr << "ERROR reading reference channel\n";
    exit(1);
  }
  tfile.getline(line, 1000);
  istringstream q2(line);
  if (!(q2 >> noise)) {
    cerr << "ERROR reading reference noise\n";
    exit(1);
  }
  if (!_flares[num].loadReference(reference_file, channel, noise)) {
    cerr << "ERROR reading reference data file \"" << reference_file << "\"\n";
    exit(1);
  }

  vector<timegen_t> refcals = readCalibrationTimes(tfile);
  _flares[num].setReferenceCalTimes(refcals.data(), refcals.size());
  _flares[num].calibrateReference();
  _flares[num].displayRadiometer(0);
  _flares[num].getAbsorption();
  //_flares[num].displayAbsorption(1);
  _flares[num].getElevation();
  _flares[num].displayElevation(1);
  _flares[num].correctChapman();
  //_flares[num].displayCorrected(3);

  tfile.getline(line, 1000);
  string goes_file = string(line);
  if (!_flares[num].loadGOES(goes_file)) {
    cerr << "ERROR reading GOES data file \"" << goes_file << "\"\n";
    exit(1);
  }
  //_flares[num].displayGOES(2);

  vector<timegen_t> goescals = readCalibrationTimes(tfile);
  _flares[num].setGOESCalTimes(goescals.data(), goescals.size());
  _flares[num].calibrateGOES();
  _flares[num].displayFitAndGOES(2);
  cout << _flarenames[num] << ":\t";
  cout << "Alpha=" << _flares[num].getAlpha();
  cout << "\tN=" << _flares[num].getN();
  cout << "\tTau=" << _flares[num].getTau()/1000000.0;
  cout << endl;
}


//////////////////////////////////////////////////////////////////
//Print a much needed error message and exit
void usage()
{
  cerr << "Usage: sacriometer <flare-config> [<flare-config> ...]\n";
  exit(1);
}
