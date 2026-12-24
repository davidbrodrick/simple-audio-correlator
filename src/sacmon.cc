//
// Copyright (C) David Brodrick
// Copyright (C) CSIRO Australia Telescope National Facility
//
// This program is free software; you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, version 2.
//
// $Id: sacmon.cc,v 1.12 2005/02/16 10:50:11 brodo Exp brodo $

#include <PlotArea.h>
#include <algorithm>
#include <vector>
#include <RFI.h>
#include <TCPstream.h>
#include <IntegPeriod.h>
#include <TimeCoord.h>
#include <ObservationRequest.h>
#include <iostream>
#include <stdlib.h>
#include <sstream>
#include <time.h>
#include <sys/time.h>
#include <math.h>

using namespace std;

//Next comes a whole bunch of variables that controls the way sacmon
//should work. Most of these are set in 'parseArgs' from arguments.
bool _writeASCII = true; //Whether or not to output ASCII text data
bool _withlines = false; //Display only post-RFI and use lines
bool _withdots = false; //Display only post-RFI and use dots
bool _LST     = false; //Recalculate all timestamps to a sidereal time?
bool _complex = false;  //Plot cross power or dodgy 'complex' measurements
string _savefile; //An empty filename selects interactive display
bool _rfi   = true; //Should we perform RFI processing
timegen_t _inttime= 30000000; //Default integration time if RFI processing
float _sigma = 1.2; //How many std dev from mean is to be considered RFI
float _noiselimit = 0; //How large can std dev be to mean else flag as RFI
vector<ObservationRequest> requests;
string _server = string("localhost");
IntegPeriod *_ref = NULL; //Amplitude reference for scaling data
int _reflen = 0; //Length of the reference
const float LONGNOTINIT = 1000.0;
float site_long = LONGNOTINIT;
float _maxscale = NAN; //Automatic unless explicitly set
float _maxxscale = NAN; //Maximum scale for cross correlation
float _minxscale = NAN; //Minimum scale for cross correlation
bool _onlyX = false; //Do we only show the fringes?
bool _noX   = false; //Do we ignore the fringes, and only show the inputs?
bool _only1 = false; //Only show input 1
bool _only2 = false; //Only show input 2
bool _invertBG = false; //Should we invert the background color?
string _comment = string(""); //Comment for top of graph

//Parse command line arguments.
void parseArgs(int argc, char *argv[]);
//Print a usage message and exit
void usage();
//Load all data specified in the command
void loadData(const ObservationRequest &request, IntegPeriod *&data, int &count);
//Write the given data to a file in native binary format
void writeData(IntegPeriod *data, int datlen, const char *fname);
//Write the given data to a file in ASCII text format
void writeASCII(IntegPeriod *data, int datlen, const char *fname);
//Do all RFI processing with user specified settings
void cleanData2(IntegPeriod *&res, int &rescount,
	       IntegPeriod *data, int count);
// A single-panel comparison overlays both requests, so its scale must cover
// both sets of processed data. Other panels each have their own scale.
struct Scale {
  float inputMax = 0;
  float crossMin = INFINITY;
  float crossMax = -INFINITY;
};

void plotRequest(PlotArea *inputs, PlotArea *cross, Scale &scale,
                 IntegPeriod *data, int count, IntegPeriod *clean, int cleanCount,
                 bool overlay, int set);

int main(int argc, char *argv[])
{
  parseArgs(argc, argv);
  if (requests.empty()) {
    cerr << "You must specify some data to view with the -F or -T options\n";
    usage();
  }

  const bool showInputs = !_onlyX;
  const bool showCross = !_noX && !_only1 && !_only2;
  if ((!showInputs && !showCross) || (_only1 && _only2)) {
    cerr << "Conflicting panel selections\n";
    return 1;
  }

  const int sets = requests.size();
  const bool singlePanel = !showInputs || !showCross;
  PlotArea::setPopulation(singlePanel ? 1 : 1 + sets);
  Scale scale;
  for (int set=0; set<sets; ++set) {
    int count = 0;
    IntegPeriod *data = NULL;
    loadData(requests[set], data, count);
    if (count==0) {
      cerr << "No data for request " << set+1 << endl;
      delete[] data;
      return 1;
    }

    IntegPeriod *clean = data;
    int cleanCount = count;
    if (_rfi) cleanData2(clean, cleanCount, data, count);
    if (cleanCount==0) {
      cerr << "No data left after filtering request " << set+1 << endl;
      delete[] data;
      return 1;
    }

    // By default the input panel belongs to the first request. Each request
    // gets its own cross-correlation panel below it.
    PlotArea *inputs = showInputs && (singlePanel || set==0)
                     ? PlotArea::getPlotArea(0) : NULL;
    PlotArea *cross = showCross
                    ? PlotArea::getPlotArea(singlePanel ? 0 : set+1) : NULL;
    if (!singlePanel) scale = Scale();
    plotRequest(inputs, cross, scale, data, count, clean, cleanCount,
                singlePanel && sets>1, set);

    writeData(clean, cleanCount, "data.out");
    if (_writeASCII) writeASCII(clean, cleanCount, "data.txt");
    if (clean!=data) delete[] clean;
    delete[] data;
  }

  return PlotArea::render(_savefile, _comment, _invertBG, "sacmon") ? 0 : 1;
}


/////////////////////////////////////////////////////////////////
//Clean the data according to any user defined arguments
void cleanData2(IntegPeriod *&res, int &rescount,
	       IntegPeriod *data, int count)
{
  if (data==NULL || count==0) return;

  res = NULL;
  rescount = 0;
  IntegPeriod *tempdata = NULL, *tempdata2 = NULL;
  int tempcount = 0, tempcount2 = 0;

  markOutliers(data, count, 2.0, 20);
  IntegPeriod::purgeFlagged(tempdata, tempcount, data, count);
  if (tempdata==NULL || tempcount==0) return;


  powerClean(tempdata, tempcount, 1.2, 20);
  IntegPeriod::purgeFlagged(tempdata2, tempcount2, tempdata, tempcount);
  delete[] tempdata;
  if (tempdata2==NULL || tempcount2==0) return;

  //Perform second pass
  markOutliers(tempdata2, tempcount2, _sigma, 20, _noiselimit?true:false);
  IntegPeriod::integrate(res, rescount, tempdata2, tempcount2, _inttime);
  delete[] tempdata2;

  cerr << "Finished cleaning data\n";
}


/////////////////////////////////////////////////////////////////
//Return the location of the specified network server
bool getServerLoc(int port, const char *server, pair_t &loc)
{
  loc.c1 = LONGNOTINIT;
  loc.c2 = LONGNOTINIT;
  SocketAddr server_addr = SocketAddr(IPaddress(server), port);

  TCPstream dsrc;
  if (dsrc.rdbuf()->connect(server_addr)!=NULL) {
      dsrc.rdbuf()->set_blocking_io(true);

      if (dsrc.good() && dsrc.rdbuf()->is_open() && !dsrc.eof()) {
	//Finally, ask it's location
	dsrc << "LOCATION\n";
	dsrc >> loc.c1 >> loc.c2;
	if (dsrc.fail() || dsrc.eof()) {
	  cerr << "Error reading location from server\n";
	  dsrc.close();
	  return false;
	}
	if (loc.c1>180.0 || loc.c1<-180.0 || loc.c2>90.0 || loc.c2<-90.0) {
	  cerr << "Returned location was invalid: " << loc.c1 << " " << loc.c2 << endl;
	  dsrc.close();
	  return false;
	}
	dsrc.close();
	cout << "Telescope location is: " << loc.c1 << " " << loc.c2 << endl;
	loc.c1 = PI*loc.c1/180.0;
        loc.c2 = PI*loc.c2/180.0;
	return true;
      }
  }
  dsrc.close();
  return false;
}


/////////////////////////////////////////////////////////////////
//Load all data specified in the request command
void loadData(const ObservationRequest &request, IntegPeriod *&data, int &count)
{
  count = 0;
  data = NULL;
  IntegPeriod *tempdata;
  int tempcount;
  timegen_t start=0, end=0;
  timegen_t realstart=-1; //earliest time out of any dataset
  for (const ObservationSource &source : request) {
    const string &str = source.filename;
    if (str.empty()) {
      start = source.start ? source.start : getAbs() - 86400000000ll;
      if (realstart==-1 || start<realstart) realstart = start;
      end = source.end ? source.end : start + 86400000000ll;
      cerr << "Loading from network:\n";

      //Work out if we should request server-side pre-processing
      bool procserver = true;
      if (_server=="localhost" || !_rfi) procserver = false;
      //And then ask the server for the data
      if (!IntegPeriod::load(tempdata, tempcount, start, end,
			     _server.c_str(), 31234, procserver)) {
	cerr << "Could not obtain requested data, quitting\n";
	exit(1);
      }
      if (tempcount==0) continue;
      if (_LST) {
	//We can ask the server exactly what its location is
	pair_t loc = {LONGNOTINIT, 0.0};
	if (!getServerLoc(31234, _server.c_str(), loc)) {
	  cerr << "Couldn't get location for " << _server << endl;
	  loc.c1 = LONGNOTINIT;
	  while (loc.c1>180.0 || loc.c1<-180.0) {
	    cerr << "Please enter the system's longitude (degrees East): ";
	    if (!(cin >> loc.c1)) usage();
	  }
          loc.c1 = PI*loc.c1/180.0;
	}
	for (int j=0; j<tempcount; j++) {
	  tempdata[j].timeStamp = Abs2LST(tempdata[j].timeStamp, loc.c1);
	}
      }
    } else {
      cerr << "Loading data from file \'" << str << "\'";
      if (!IntegPeriod::load(tempdata, tempcount, str.c_str())) {
	cerr << "Could not obtain requested data, quitting\n";
	exit(1);
      }
      if (tempcount==0) continue;
      start = tempdata[0].timeStamp;
      if (realstart==-1 || start<realstart) realstart = start;
      cerr << "\tOK " << tempcount << " loaded\n";
      // IntegPeriod::load has already processed any raw audio.
      for (int i=0; i<tempcount; i++) {
        if (_LST && tempdata[i].timeStamp>86400000000ll) {
	  if (site_long == LONGNOTINIT) {
	    //Need to tell user to specify the longitude
	    cerr << "In order to convert " << str << " to LST you must\n";
	    while (site_long>180.0 || site_long<-180.0) {
	      cerr << "enter the telescope longitude: ";
	      if (!(cin >> site_long)) usage();
	    }
	    site_long = PI*site_long/180.0;
	  }
	  tempdata[i].timeStamp = Abs2LST(tempdata[i].timeStamp, site_long);
	}
      }
    }

    if (_LST) {
      // Catch sidereal wrap before merging independent observations.
      IntegPeriod::sort(tempdata, tempcount);
    }
    if (_ref && (!_LST || _rfi))
      IntegPeriod::translate(tempdata, tempcount, _ref, _reflen);

    if (tempcount!=0 && count!=0) {
      //Merge the new data
      cerr << "Merging\t";
      IntegPeriod *previous = data;
      IntegPeriod::merge(data, count, previous, count, tempdata, tempcount);
      delete[] previous;
      delete[] tempdata;
      cerr << "DONE\n";
    } else if (tempcount!=0) {
      data = tempdata;
      count = tempcount;
    }
  }

  if (!_LST) {
    for (int i=0; i<count; i++) data[i].timeStamp -= realstart;
  }
  cerr << "END DATA SET\n";
}


static float hours(const IntegPeriod &period)
{
  return period.timeStamp / 3600000000.0;
}

// Reuse the same time axis when plotting multiple fields from one dataset.
static void drawGraphs(PlotArea *inputs, PlotArea *cross,
                       const IntegPeriod *data, int count, bool lines, int colourOffset)
{
  vector<float> times(count), values(count);
  for (int i=0; i<count; ++i) times[i] = hours(data[i]);

  auto draw = [&](PlotArea *panel, float IntegPeriod::*field, int colour) {
    for (int i=0; i<count; ++i) values[i] = data[i].*field;
    colour += colourOffset;
    // Don't join phase samples across the wrap at +/- pi.
    if (lines && field!=&IntegPeriod::phase && count>1)
      panel->plotLine(count, times.data(), values.data(), colour+1);
    else
      panel->plotPoints(count, times.data(), values.data(), colour + (lines ? 1 : 0));
  };

  if (inputs) {
    if (_complex) {
      draw(inputs, &IntegPeriod::amplitude, 2);
    } else {
      if (!_only2) draw(inputs, &IntegPeriod::power1, 2);
      if (!_only1) draw(inputs, &IntegPeriod::power2, 4);
    }
  }
  if (cross) draw(cross, _complex ? &IntegPeriod::phase : &IntegPeriod::powerX, 6);
}


void plotRequest(PlotArea *inputs, PlotArea *cross, Scale &scale,
                 IntegPeriod *data, int count, IntegPeriod *clean, int cleanCount,
                 bool overlay, int set)
{
  // loadData has already converted timestamps to elapsed or sidereal time.
  // Setting X clears the series, so initialise an overlaid panel only once.
  if (!overlay || set==0) {
    const char *timeLabel = _LST ? "Local Sidereal Time (Hours)" : "Time (Hours)";
    float tmin = min(hours(data[0]), hours(clean[0]));
    float tmax = max(hours(data[count-1]), hours(clean[cleanCount-1]));
    if (inputs) {
      inputs->setTitle(_complex ? "Visibility Amplitude" : "Input Powers");
      inputs->setAxisX(timeLabel, tmax, tmin, overlay);
    }
    if (cross) {
      cross->setTitle(_complex ? "Visibility Phase" : "Cross Correlation");
      cross->setAxisX(timeLabel, tmax, tmin, overlay);
    }
  }

  // Scale to the filtered traces so that isolated RFI spikes in the raw
  // points don't compress the measurements of interest.
  for (int i=0; i<cleanCount; ++i) {
    if (_complex) {
      scale.inputMax = max(scale.inputMax, clean[i].amplitude);
    } else {
      if (!_only2) scale.inputMax = max(scale.inputMax, clean[i].power1);
      if (!_only1) scale.inputMax = max(scale.inputMax, clean[i].power2);
      scale.crossMin = min(scale.crossMin, clean[i].powerX);
      scale.crossMax = max(scale.crossMax, clean[i].powerX);
    }
  }

  if (inputs) {
    float ymax = isnan(_maxscale) ? 1.1f * scale.inputMax : _maxscale;
    inputs->setAxisY(_complex ? "Amplitude" : "Power", ymax, 0, false);
    if (_ref && _LST && _rfi && set==0 && !_complex) {
      vector<float> times(_reflen), values(_reflen);
      for (int i=0; i<_reflen; ++i) {
        times[i] = hours(_ref[i]);
        values[i] = _ref[i].power1;
      }
      inputs->plotPoints(_reflen, times.data(), values.data(), 2);
    }
  }

  if (cross) {
    if (_complex) {
      cross->setAxisY("Phase (radians)", PI, -PI, false);
    } else {
      float margin = (scale.crossMax - scale.crossMin) / 8;
      float ymax = isnan(_maxxscale) ? scale.crossMax + margin : _maxxscale;
      float ymin = isnan(_minxscale) ? scale.crossMin - margin : _minxscale;
      cross->setAxisY("Correlation", ymax, ymin, false);
    }
  }

  // Use a different pair of colours for the second request on a shared panel.
  int colourOffset = overlay && set==1 ? (inputs ? 4 : -4) : 0;
  if (!_withlines && !_withdots)
    drawGraphs(inputs, cross, data, count, false, colourOffset);
  drawGraphs(inputs, cross, clean, cleanCount, !_withdots, colourOffset);
}


////////////////////////////////////////////////////////////////////////
//Write the given data to a file in native binary format
void writeData(IntegPeriod *data, int datlen, const char *fname) {
  ofstream datfile(fname, ios::out|ios::binary);
  for (int i=0; i<datlen; i++) {
    datfile << data[i];
  }
}


////////////////////////////////////////////////////////////////////////
//Write the given data to a file in ASCII text format
void writeASCII(IntegPeriod *data, int datlen, const char *fname) {
  ofstream txtfile(fname, ios::out);
  for (int i=0; i<datlen; i++) {
    txtfile << (data[i].timeStamp/1000000.0) << " " <<
      data[i].power1 << " " <<
      data[i].power2 << " " <<
      data[i].powerX << "\n";
  }
}


/////////////////////////////////////////////////////////////////
//Big ugly thing to parse some cryptic command line arguments
void parseArgs(int argc, char *argv[])
{
  if (argc<3) usage();

  int i=1;
  //Loop throught the arguments
  for (; i<argc; i++) {
    string tempstr;
    tempstr = (argv[i]);

    if (tempstr == "-R") {
      if (i+1>=argc) usage();
      istringstream tmp(argv[i+1]);
      bool yesno;
      tmp >> yesno;
      if (tmp.fail()) {usage();}
      _rfi = yesno;
      cerr << "Turning RFI removal " << (_rfi?"ON":"OFF") << endl;
      i+=1;
    } else if (tempstr == "-I") {
      if (argc<i+2) {
        cerr << "Insufficient arguments after -I option\n";
        usage();
      }

      istringstream tmp(argv[i+1]);
      tmp >> _inttime;
      if (tmp.fail() || _inttime<=0) usage();
      _inttime *= 1000000;
      cerr << "Using " << _inttime/1000000 << " second integration periods\n";
      i+=1;
    } else if (tempstr == "-S") {
      if (argc<i+2) {
        cerr << "Insufficient arguments after -S option\n";
        usage();
      }
      istringstream tmp(argv[i+1]);
      tmp >> _sigma;
      if (tmp.fail()) {usage();}
      cerr << "Will discard points more than " << _sigma << " std dev above mean\n";
      i+=1;
    } else if (tempstr == "-N") {
      if (argc<i+2) {
        cerr << "Insufficient arguments after -N option\n";
        usage();
      }

      istringstream tmp(argv[i+1]);
      tmp >> _noiselimit;
      if (tmp.fail()) {usage();}
      cerr << "Will discard blocks noisier than " << _noiselimit << endl;
      i+=1;
    } else if (tempstr == "-x") {
      if (i+1>=argc) usage();
      istringstream tmp(argv[i+1]);
      tmp >> _server;
      cerr << "Will load network data from: " << _server << endl;
      i++;
    } else if (tempstr == "-X") {
      _onlyX = true;
      cerr << "Will only show the fringes in the graphs\n";
    } else if (tempstr == "-noX") {
      _noX = true;
      cerr << "Will only show the two inputs in the graphs\n";
    } else if (tempstr == "-1") {
      _only1 = true;
      cerr << "Will only show input 1 in the graphs\n";
    } else if (tempstr == "-2") {
      _only2 = true;
      cerr << "Will only show input 2 in the graphs\n";
    } else if (tempstr == "-w" || tempstr == "-white") {
      _invertBG = true;
      cerr << "Will use a white background\n";
    } else if (tempstr == "-max") {
      if (argc<i+2) {
        cerr << "Insufficient arguments after -max option\n";
        usage();
      }
      istringstream tmp(argv[i+1]);
      tmp >> _maxscale;
      if (tmp.fail()) {usage();}
      cerr << "Setting maximum scale for inputs to " << _maxscale << endl;
      i+=1;
    } else if (tempstr == "-maxX") {
      if (argc<i+2) {
        cerr << "Insufficient arguments after -maxX option\n";
        usage();
      }
      istringstream tmp(argv[i+1]);
      tmp >> _maxxscale;
      if (tmp.fail()) {usage();}
      cerr << "Setting maximum scale for cross-correlation to " << _maxxscale << endl;
      i+=1;
    } else if (tempstr == "-minX") {
      if (argc<i+2) {
        cerr << "Insufficient arguments after -minX option\n";
        usage();
      }
      istringstream tmp(argv[i+1]);
      tmp >> _minxscale;
      if (tmp.fail()) {usage();}
      cerr << "Setting minimum scale for cross-correlation to " << _minxscale << endl;
      i+=1;
    } else if (tempstr == "-O") {
      if (i+1>=argc || !*argv[i+1]) usage();
      _savefile = argv[++i];
    } else if (tempstr == "-comment" || tempstr == "--comment") {
      //Ensure the argument follows, the shell decodes any ""'s for us
      if (argc<=i+1){
        cerr << "ERROR: The \"" << tempstr << "\" command requires a \"comment\" argument, eg:\n";
        cerr << "\t" << tempstr << " \"2005/02/17, Bloggsville Observatory, 10MHz\"\n";
        exit(1);
      }
      _comment = string(argv[i+1]);
      i+=1;
    } else if (tempstr == "-C") {
      _complex = true;
      cerr << "Will display \"complex\" visibilities\n";
    } else if (tempstr == "-l") {
      if (argc<i+2) {
	cerr << "Insufficient arguments after -l option\n";
	usage();
      }
      istringstream tmp(argv[i+1]);
      tmp >> site_long;
      if (tmp.fail() || site_long>180.0 || site_long<-180.0) {
	cerr << "ERROR: Longitude must be in degrees (East is +ve)\n";
	usage();
      }
      cerr << "Telescope longitude is " << site_long << endl;
      site_long = PI*site_long/180.0;
      i+=1;
    } else if (tempstr == "-LST") {
      _LST = true;
      cerr << "Will convert times from absolute to local sidereal\n";
    } else if (tempstr == "-L") {
      _withlines = true;
      cerr << "Only clean lines will be drawn\n";
    } else if (tempstr == "-D") {
      cerr << "Clean data will be displayed with dots\n";
      _withdots = true;
    } else if (tempstr == "-ref" || tempstr == "-r") {
      if (i+1>=argc) usage();
      if (!IntegPeriod::load(_ref, _reflen, argv[i+1])) {
	cerr << "ERROR: Couldn't load reference file: "
	  << argv[i+1] << endl;
	usage();
      }
      if (_ref==NULL || _reflen==0) {
	cerr << "Couldn't load data from " << argv[i+1] << endl;
	usage();
      }

      cerr << "Will scale input channels to " << argv[i+1] << " reference\n";
      cerr << "Reference has " << _reflen << " periods\n";
      i+=1;
    } else if (tempstr=="-T" || tempstr=="-F") {
      if (requests.size()==2) {
        cerr << "At most two separate datasets can be compared\n";
        usage();
      }
      requests.emplace_back();
      if (!parseObservationRequest(argc, argv, i, requests.back())) usage();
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
  cerr << "\nUsage: sacmon [-F file | -T start end] [options] [-O plot-file]\n"
    << "See doc/sacmon.md for usage details.\n\n";
  exit(1);
}
