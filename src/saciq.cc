//
// Copyright (C) David Brodrick
// Copyright (C) CSIRO Australia Telescope National Facility
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, version 2.
//
// $Id: saciq.cc,v 1.3 2004/04/07 13:16:48 brodo Exp brodo $

//Generates complex data from separate in-phase and quadrature data.


#include <PlotArea.h>
#include <IntegPeriod.h>
#include <TimeCoord.h>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>
#include <algorithm>
#include <iterator>
#include <map>
#include <math.h>
#include <cstdlib>

using namespace::std;

string _savefile;
bool _writeASCII = true; //Whether or not to output ASCII text data
IntegPeriod *_I = NULL; //The "in-phase" data for quadrature analysis
int _Ilen = 0; //Length of the in-phase dataset
IntegPeriod *_Q = NULL; //The "quadrature" data for quadrature analysis
int _Qlen = 0; //Length of the quadrature dataset
bool _flip = false; //Negate the phases

//Calibration parameters
float _Bi = 0.0; //Bias (offset) of in-phase fringes
float _Bq = 0.0; //Bias of quadrature fringes
float _a  = 1.0; //Gain scalar for in-phase data
float _phi = 0.0; //Phase correction to apply to quadrature data


/////////////////////////////////////////////////////////////////
//Generate new "quadrature dataset" from I and Q data
void getquadrature(IntegPeriod *&res, int &reslen,
		   IntegPeriod *i, int ilen,
		   IntegPeriod *q, int qlen,
		   float Bi, float Bq,
		   float a,  float phi);
//Parse the command line options.
void parseArgs(int argc, char *argv[]);
//Write the given data to a file in native binary format
void writeData(IntegPeriod *data, int datlen, const char *fname);
//Write the given data to a file in ASCII text format
void writeASCII(IntegPeriod *data, int datlen, const char *fname);
//Print a usage message and exit
void usage();



/////////////////////////////////////////////////////////////////
int main (int argc, char *argv[])
{
  //Parse user arguments and set variables appropriately
  parseArgs(argc, argv);

  if (_I==NULL || _Q==NULL) {
    cerr << "You must specify both in-phase (-i) and quadrature (-q) data\n";
    usage();
  }

  IntegPeriod *data = NULL;
  int datalen = 0;

  cerr << "Matching data and calculating: please wait...\n";
  getquadrature(data, datalen, _I, _Ilen, _Q, _Qlen,
		_Bi, _Bq, _a, _phi);
  delete[] _I;
  delete[] _Q;
  if (datalen==0) {
    delete[] data;
    cerr << "No matching in-phase and quadrature data to plot\n";
    return 1;
  }
  writeData(data, datalen, "complex.out");
  if (_writeASCII) writeASCII(data, datalen, "complex.txt");

  PlotArea::setPopulation(3);

  vector<float> temp(datalen), timedata(datalen);
  float maxpow = 0.0;
  for (int i=0; i<datalen;i++) {
      temp[i] = data[i].amplitude;
      if (temp[i]>maxpow) maxpow = temp[i];
      timedata[i] = data[i].timeStamp/float(3600000000.0);
  }
  PlotArea *x = PlotArea::getPlotArea(1);
  x->setTitle("Amplitude");
  x->setAxisY("Amplitude", maxpow, 0.0, false);
  x->setAxisX("Local Sidereal Time (Hours)", timedata[datalen-1], timedata[0], false);
  x->plotLine(datalen, timedata.data(), temp.data(), 4);


  for (int i=0; i<datalen;i++) {
      temp[i] = data[i].phase;
  }
  x = PlotArea::getPlotArea(2);
  x->setTitle("Phase");
  x->setAxisY("Phase", PI, -PI, false);
  x->setAxisX("Local Sidereal Time (Hours)", timedata[datalen-1], timedata[0], false);
  x->plotPoints(datalen, timedata.data(), temp.data(), 10);

  float minpow = 0.0;
  maxpow = 0.0;
  vector<float> temp2(datalen);
  for (int i=0; i<datalen;i++) {
    temp[i] = data[i].power1;
    temp2[i] = data[i].power2;
    if (temp[i]>maxpow) maxpow = temp[i];
    if (temp[i]<minpow) minpow = temp[i];
    if (temp2[i]>maxpow) maxpow = temp2[i];
    if (temp2[i]<minpow) minpow = temp2[i];
    timedata[i] = data[i].timeStamp/float(3600000000.0);
  }
  x = PlotArea::getPlotArea(0);
  x->setTitle("Observed Fringe Patterns");
  x->setAxisY("Power", maxpow, minpow, false);
  x->setAxisX("Local Sidereal Time (Hours)", timedata[datalen-1], timedata[0], false);
  x->plotPoints(datalen, timedata.data(), temp.data(), 2);
  x->plotPoints(datalen, timedata.data(), temp2.data(), 6);

  delete[] data;
  return PlotArea::render(_savefile, "", false, "saciq") ? 0 : 1;
}


/////////////////////////////////////////////////////////////////
//Big ugly thing to parse some cryptic command line arguments
void parseArgs(int argc, char *argv[])
{
  for (int i=1; i<argc; ++i) {
    string option(argv[i]);
    if (option=="-f") {
      _flip = true;
      cerr << "Will negate the output phases\n";
      continue;
    }

    if (++i>=argc || !*argv[i]) {
      cerr << "Missing argument for " << option << endl;
      usage();
    }
    const char *value = argv[i];
    if (option=="-O") {
      _savefile = value;
    } else if (option=="-i" || option=="-q" || option=="-Q") {
      bool inPhase = option=="-i";
      IntegPeriod *&data = inPhase ? _I : _Q;
      int &count = inPhase ? _Ilen : _Qlen;
      delete[] data;
      if (!IntegPeriod::load(data, count, value) || !data || count==0) {
        cerr << "Could not load " << value << endl;
        usage();
      }
      cerr << (inPhase ? "I" : "Q") << " has " << count << " periods\n";
    } else if (option=="-p" || option=="-phi" || option=="-bi" || option=="-bq") {
      istringstream input(value);
      float correction;
      if (!(input >> correction) || !input.eof()) usage();
      if (option=="-bi") {
        _Bi = correction;
        cerr << "Will correct for " << _Bi << " bias on in-phase channel\n";
      } else if (option=="-bq") {
        _Bq = correction;
        cerr << "Will correct for " << _Bq << " bias on quadrature channel\n";
      } else {
        _phi = PI*correction/180.0;
        cerr << "Will correct for " << correction << " degree quadrature phase error\n";
      }
    } else {
      cerr << "Unknown option " << option << endl;
      usage();
    }
  }
}


/////////////////////////////////////////////////////////////////
// Index the input files once. A nearest timestamp is either at the lower
// bound or immediately before it, even if the file is out of order.
using TimeIndex = map<timegen_t, int>;

static int nearest(const TimeIndex &index, timegen_t time, bool preferLast)
{
  auto next = index.lower_bound(time);
  if (next==index.begin()) return next->second;
  auto prior = prev(next);
  if (next==index.end()) return prior->second;

  timegen_t before = time - prior->first;
  timegen_t after = next->first - time;
  if (before==after)
    return preferLast ? max(prior->second, next->second) : min(prior->second, next->second);
  return before < after ? prior->second : next->second;
}


/////////////////////////////////////////////////////////////////
//Generate new "quadrature dataset" from I and Q data
void getquadrature(IntegPeriod *&res, int &reslen,
		   IntegPeriod *i, int ilen,
		   IntegPeriod *q, int qlen,
		   float Bi, float Bq,
		   float a,  float phi)

{
  res = NULL;
  reslen = 0;

  float cphi = cos(phi);
  float sphi = sin(phi);
  float A = 1.0/a;
  float C = -sphi/(a*cphi);
  float D = 1.0/cphi;

  if (ilen==0 || qlen==0) return;

  // Preserve the original tie rules, including duplicate timestamps.
  // Use the first I record and the last Q record at equal distances.
  TimeIndex inPhase, quadrature;
  for (int n=0; n<ilen; ++n) inPhase.emplace(i[n].timeStamp, n);
  for (int n=0; n<qlen; ++n) quadrature[q[n].timeStamp] = n;

  res = new IntegPeriod[min(ilen, qlen)];
  int resi = 0;
  for (int i1=0; i1<ilen; i1++) {
    int q1 = nearest(quadrature, i[i1].timeStamp, true);
    if (nearest(inPhase, q[q1].timeStamp, false)!=i1) continue;

    res[resi].timeStamp = (i[i1].timeStamp+q[q1].timeStamp)/2ll;
    res[resi].powerX = 0.0; //What can we do here?

    float thisi = i[i1].powerX - Bi;
    float thisq = q[q1].powerX - Bq;
    thisq = C*thisi + D*thisq;
    thisi = A*thisi;

    res[resi].power1 = thisi;
    res[resi].power2 = thisq;

    res[resi].amplitude = sqrt(thisi*thisi + thisq*thisq);
    res[resi].phase = atan2(thisq, thisi);
    if (_flip) res[resi].phase = -res[resi].phase;
    resi++;
    reslen++;
  }
  cout << "Of " << ilen << " and " << qlen << " arguments " << reslen
       << " were time-matched\n";
}


////////////////////////////////////////////////////////////////////////
//Write the given data to a file in native binary format
void writeData(IntegPeriod *data, int datlen, const char *fname) {
  ofstream datfile(fname, ios::out|ios::binary);
  for (int i=0; i<datlen; i++) datfile << data[i];
}


////////////////////////////////////////////////////////////////////////
//Write the given data to a file in ASCII format
void writeASCII(IntegPeriod *data, int datlen, const char *fname) {
  ofstream txtfile(fname, ios::out);
  for (int i=0; i<datlen; i++) {
    txtfile << (data[i].timeStamp/1000000.0) << " " <<
      data[i].amplitude << " " << (data[i].phase*360)/(2*PI) << "\n";
  }
}


/////////////////////////////////////////////////////////////////
//Print a usage message and exit
void usage()
{
  cerr << "\nsaciq: Calculate complex data from separate in-phase and "
    << "quadrature-phase\ndata generated by the simple audio correlator\n"
    << "USAGE: saciq -i <file> -q <file>\n"
    << "\t-i\tSAC data file containing in-phase data\n"
    << "\t-q\tSAC data file containing quadrature-phase data\n"
    << "\t-bi\tCorrect for this \"DC\" offset in the in-phase fringes\n"
    << "\t-bq\tCorrect for this \"DC\" offset in the quadrature fringes\n"
    << "\t-p\tCorrect for this non-orthogonal phase error (degrees)\n"
    << "\t-f\tFlip the output phases (ie, as if antennas were swapped)\n"
    << "\t-O\tPrint the graph to this file instead of screen\n"
    << "See doc/saciq.md for usage details.\n\n";
  exit(1);
}
