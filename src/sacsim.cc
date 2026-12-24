//
// Copyright (C) David Brodrick
// Copyright (C) CSIRO Australia Telescope National Facility
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, version 2.
//
// $Id: $

#include <PlotArea.h>
#include <RFI.h>
#include <IntegPeriod.h>
#include <TimeCoord.h>
#include <Site.h>
#include <Source.h>
#include <iostream>
#include <stdlib.h>
#include <string>
#include <iomanip>
#include <time.h>
#include <sys/time.h>
#include <math.h>
#include <cstring>

using namespace::std;

int _numsources = 0;
Source **_sources = NULL;
Site *_site = NULL;

//Print a usage message and exit
void usage();

/////////////////////////////////////////////////////////////////
int main (int argc, char *argv[])
{
  ///LOOP THROUGH COMMAND LINE ARGUMENTS AND COUNT NUMBER OF SOURCES
  for (int i=1; i<argc; i++)
    if (strcmp(argv[i], "-s")==0) _numsources++;
  if (_numsources==0) usage();
  _sources = new Source*[_numsources];
  _numsources = 0;

  ///THE FIRST ARGUMENT SHOULD DEFINE THE SITE TO SIMULATE
  string arg1 = string(argv[1]);
  _site = Site::parseSite(arg1);
  if (_site==NULL) {
    exit(1);
  }

  ///GO THROUGH THE REST OF THE ARGUMENTS PARSING SOURCES
  string savefile;
  for (int i=2; i<argc; i++) {
    if (strcmp(argv[i], "-s")==0) {
      if (++i>=argc) usage();
      string arg = string(argv[i]);
      _sources[_numsources] = AstroPointSource::parseSource(arg);
      if (_sources[_numsources]==NULL) {
        exit(1);
      }
      _numsources++;
    } else if (strcmp(argv[i], "-O")==0) {
      if (++i>=argc || !*argv[i]) usage();
      savefile = argv[i];
    } else {
      usage();
    }
  }
  if (_numsources==0) usage();

  ///ALLOCATE THE MEMORY FOR OUR RESULT DATA
  const int numperiods = 8640; //Every 10s
  IntegPeriod *data = new IntegPeriod[numperiods];
  for (int i=0; i<numperiods; i++) {
    data[i].timeStamp = i * 10000000LL;
    data[i].power1 = 0.0;
    data[i].power2 = 0.0;
    data[i].powerX = 0.0;
    data[i].phase = 0.0;
    data[i].amplitude = 0.0;
  }

  ///CALCULATE THE RESPONSE OF THE INTERFEROMETER
  for (int i=0; i<_numsources; i++) {
    _site->getResponse(data, numperiods, *_sources[i]);
  }

  ///WRITE THE OUTPUT FILE
  ofstream datfile("sim.out", ios::out|ios::binary);
  for (int i=0; i<numperiods; i++) datfile << data[i];

  PlotArea::setPopulation(3);

  float temp[numperiods];
  float timedata[numperiods];
  float max = 0;
  float min = 0;
  for (int i=0; i<numperiods;i++) {
    temp[i] = data[i].powerX;
    if (temp[i]>max) max=temp[i];
    if (temp[i]<min) min=temp[i];
    timedata[i] = data[i].timeStamp/float(3600000000.0);
  }
  PlotArea *x = PlotArea::getPlotArea(0);
  x->setTitle("In-phase Channel Fringes");
  x->setAxisY("Power", max, min, false);
  x->setAxisX("Time (Hours)", timedata[numperiods-1], timedata[0], false);
  x->plotLine(numperiods, timedata, temp, 2);

  max = 0;
  for (int i=0; i<numperiods;i++) {
    temp[i] = data[i].amplitude;
    if (temp[i]>max) max=temp[i];
  }
  x = PlotArea::getPlotArea(1);
  x->setTitle("Amplitude");
  x->setAxisY("Power", max, 0, false);
  x->setAxisX("Time (Hours)", timedata[numperiods-1], timedata[0], false);
  x->plotLine(numperiods, timedata, temp, 4);

  for (int i=0; i<numperiods;i++) {
    temp[i] = data[i].phase;
  }
  x = PlotArea::getPlotArea(2);
  x->setTitle("Phase");
  x->setAxisY("Phase", PI, -PI, false);
  x->setAxisX("Time (Hours)", timedata[numperiods-1], timedata[0], false);
  x->plotPoints(numperiods, timedata, temp, 3);

  return PlotArea::render(savefile, "", false, "sacsim") ? 0 : 1;
}


/////////////////////////////////////////////////////////////////
//Print a usage message and exit
void usage()
{
  cerr << "\nUSAGE: sacsim <site_def> -s <source_def1> -s <source_defN> <-O out.png>\n";
  cerr << " This models the interferometer amplitude and phase reponse to a number of\n";
  cerr << " astronomical radio sources.\n";
  cerr << endl;
  cerr << " The site definition must come first in the format \"lon lat EW NS F phi\"\n";
  cerr << " (the quotes are required). Where:\n";
  cerr << "  lon\tObserving site longitude in degrees (east is positive)\n";
  cerr << "  lat\tObserving site latitude in degrees (north is positive)\n";
  cerr << "  EW\tEast-west baseline component, in metres\n";
  cerr << "  NS\tNorth-south baseline component, in metres\n";
  cerr << "  F\tObserving frequency in MHz\n";
  cerr << "  phi\tphase offset, in degrees\n";
  cerr << endl;
  cerr << " Then comes however many source definitions you wish to include. Each of\n";
  cerr << " these has the form -s \"RA Dec Flux [Size]\" (again the quotes are required).\n";
  cerr << " Where:\n";
  cerr << "  RA\tRight ascension of the radio source, in hours\n";
  cerr << "  Dec\tDeclination of the source, in degrees (north is positive)\n";
  cerr << "  Flux\tSource flux, in arbitrary units, Janskies if you like\n";
  cerr << "  Size\tOptional source radius in degrees, otherwise point source assumed\n";
  cerr << endl;
  exit(1);
}


