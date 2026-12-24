/* Copyright (C) David Brodrick 2001-08-04
 * Copyright (C) CSIRO Australia Telescope National Facility
 *
 * This code is licenced under the GPL version 2.
 */

#ifndef SAC_PLOTAREA_H
#define SAC_PLOTAREA_H

#include <iosfwd>
#include <string>
#include <vector>

// Collect the panels of one figure. Callers can immediately reuse their arrays.
class PlotArea {
public:
    static bool setPopulation(int count);
    static int getPopulation();
    static PlotArea *getPlotArea(int index);

    // Render a complete figure to a file or a persistent window.
    static bool render(const std::string &filename = "",
                       const std::string &comment = "", bool whiteBackground = false,
                       const std::string &windowTitle = "SAC");
    // Replace the current frame in this program's live gnuplot window.
    static bool update(const std::string &windowTitle = "SAC");
    static bool finishLive();

    void setTitle(const std::string &title);
    // Setting the time axis starts a fresh frame for this panel only.
    void setAxisX(const std::string &title, float max, float min, bool autoscale);
    void setAxisY(const std::string &title, float max, float min, bool autoscale);
    void clear();

    void plotLine(int n, const float *x, const float *y, int colour);
    void plotPoints(int n, const float *x, const float *y, int colour);
    void plotLogLine(int n, const float *x, const float *y, int colour);
    void plotLogPoints(int n, const float *x, const float *y, int colour);
    void drawContours(float **data, int len1, int len2,
                      int min1, int min2, int max1, int max2,
                      float off1, float off2, float sca1, float sca2);

private:
    struct Axis {
        std::string label;
        float min, max;
        bool autoscale;
    };
    struct Series {
        bool lines;
        int colour;
        std::vector<float> x, y;
    };

    std::string title;
    Axis xAxis = {"", 0, 1, true};
    Axis yAxis = {"", 0, 1, true};
    bool logY = false;
    std::vector<Series> series;
    std::string contours;

    void addSeries(int n, const float *x, const float *y, int colour, bool lines);
    void draw(std::ostream &out, bool white) const;
    static std::string figure(const std::string &terminal, const std::string &comment,
                              bool white, const std::string &windowTitle);
    static std::vector<PlotArea> panels;
};

#endif
