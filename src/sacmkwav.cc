//
// Copyright (C) David Brodrick
// Copyright (C) CSIRO Australia Telescope National Facility
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, version 2.
//
//$Id: sacmkwav.cc,v 1.3 2004/04/15 12:25:26 brodo Exp $

//SACMKWAV is for downloading raw audio data and building a .wav file

#include <TCPstream.h>
#include <IntegPeriod.h>
#include <TimeCoord.h>
#include <ObservationRequest.h>
#include <iostream>
#include <sstream>
#include <cstdlib>

using namespace::std;

vector<ObservationRequest> requests;
string _server = string("localhost");
int _samprate = 0; //Sampling rate of local recordings

//Parse command line arguments.
void parseArgs(int argc, char *argv[]);
//Print a usage message and exit
void usage();
//Manages loading of a data request and .wav file generation
void doRequest(const ObservationRequest &request);
//Load all data specified in the command
int loadData(const ObservationRequest &request, IntegPeriod *&data, int &count);


/////////////////////////////////////////////////////////////////
int main (int argc, char *argv[])
{
  //Parse user arguments and set variables appropriately
  parseArgs(argc, argv);

  //Each data request specifies some data we want to load, process
  //or display
  if (requests.empty()) {
    cerr << "You must specify some data to get with the -F or -T options\n";
    usage();
  }

  for (const ObservationRequest &request : requests) doRequest(request);
  return 0;
}


/////////////////////////////////////////////////////////////////
//Service a request by loading, processing and displaying
void doRequest(const ObservationRequest &request)
{
  int count = 0;
  IntegPeriod *data = NULL;

  int rate = loadData(request, data, count);
  if (count==0) {
    cerr << "No data was returned for that time!\n";
    return;
  }

  //Write data to file
  cerr << "Writing stereo samples at " << rate << " Hz\n";
  if (!IntegPeriod::writeWAVE(data, count, rate, "data.wav")) {
    delete[] data;
    exit(1);
  }
  ofstream recording("data.out", ios::binary);
  IntegPeriod::write(data, count, recording);
  recording.close();
  delete[] data;
  if (!recording) {
    cerr << "Could not write data.out\n";
    exit(1);
  }
}


/////////////////////////////////////////////////////////////////
//Load all data specified in the request command
int loadData(const ObservationRequest &request, IntegPeriod *&data, int &count)
{
  int rate = 0;
  count = 0;
  data = NULL;
  IntegPeriod *tempdata;
  int tempcount;
  for (const ObservationSource &source : request) {
    int inputRate = _samprate;
    if (source.filename.empty()) {
      timegen_t start = source.start ? source.start : getAbs();
      timegen_t end = source.end ? source.end : start + 15000000ll;
      cerr << "Loading from network:\n";

      if (!IntegPeriod::loadraw(tempdata, tempcount, start, end,
				inputRate, _server.c_str())) {
        cerr << "Could not obtain requested data, quitting\n";
        exit(1);
      }
    } else {
      if (_samprate <= 0) {
        cerr << "Use -r to specify the sample rate of local recordings.\n";
        exit(1);
      }
      const string &str = source.filename;
      cerr << "Loading data from file \'" << str << "\'";
      if (!IntegPeriod::load(tempdata, tempcount, str.c_str(), true)) {
        cerr << "Could not obtain requested data, quitting\n";
        exit(1);
      }
    }

    if (tempcount == 0) continue;
    if (count && rate != inputRate) {
      cerr << "Cannot combine recordings with different sample rates\n";
      exit(1);
    }
    rate = inputRate;
    if (count!=0) {
      cerr << "Merging\t";
      IntegPeriod *original = data;
      IntegPeriod::merge(data, count, original, count, tempdata, tempcount);
      delete[] original;
      delete[] tempdata;
      cerr << "DONE\n";
    } else {
      //First data, no point 'merging'
      data = tempdata;
      count = tempcount;
    }
  }
  cerr << "END DATA SET\n";
  return rate;
}


/////////////////////////////////////////////////////////////////
//Parse command line arguments
void parseArgs(int argc, char *argv[])
{
  if (argc<3) usage();

  int i=1;
  //Loop throught the arguments
  for (; i<argc; i++) {
    string tempstr;
    tempstr = (argv[i]);

    if (tempstr == "-x") {
      if (i+1 >= argc) usage();
      istringstream tmp(argv[i+1]);
      tmp >> _server;
      cerr << "Will load network data from: " << _server << endl;
      i++;
    } else if (tempstr=="-T" || tempstr=="-F") {
      requests.emplace_back();
      if (!parseObservationRequest(argc, argv, i, requests.back())) usage();
    } else if (tempstr=="-r") {
      //Specify the sampling rate
      if (i+1 >= argc) usage();
      istringstream tmp(argv[i+1]);
      if (!(tmp >> _samprate) || !tmp.eof() || _samprate<=0) usage();
      cerr << "Will write data with " << _samprate << " sampling rate\n";
      i++;
    } else {
      cerr << "Bad argument \'"<< tempstr << "\'\n";
      usage();
    }
  }
}


/////////////////////////////////////////////////////////////////
//Print a usage message and exit
void usage()
{
  cerr << "\nUsage: sacmkwav -F recording.dat -r rate\n"
    << "       sacmkwav [-x server] -T start end\n"
    << "See doc/sacmkwav.md for usage details.\n\n";
  exit(1);
}
