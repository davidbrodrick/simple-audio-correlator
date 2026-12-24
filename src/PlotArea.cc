// Copyright (C) David Brodrick, CSIRO Australia Telescope National Facility
// Distributed under the GNU General Public License, version 2.

#include <PlotArea.h>
#include <algorithm>
#include <cerrno>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <sys/socket.h>
#include <sys/wait.h>
#include <unistd.h>

using namespace std;

namespace {
// One child per live application. Send complete figures through a private
// socket, so closing a plot cannot deliver SIGPIPE to the SAC client.
class Gnuplot {
public:
    ~Gnuplot() { finish(); }

    bool start(int output, bool persist, bool xwd = false) {
        int sockets[2];
        if (socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, sockets) < 0) {
            perror("Cannot create gnuplot connection");
            return false;
        }
        child = fork();
        if (child == 0) {
            close(sockets[0]);
            if (dup2(sockets[1], STDIN_FILENO) < 0 ||
                (output >= 0 && dup2(output, STDOUT_FILENO) < 0)) {
                perror("Cannot redirect gnuplot I/O");
                _exit(1);
            }
            close(sockets[1]);
            if (output >= 0) close(output);

            const char *checkDisplay =
                "if (GPVAL_TERM eq 'unknown') { exit error 'No gnuplot display. "
                "Select GNUTERM or use file output.' }";
            if (xwd) {
                // No native XWD terminal. Only this optional format needs
                // ImageMagick. No user text or filenames enter the command.
                execl("/bin/sh", "sh", "-c",
                      "gnuplot -d | if command -v magick >/dev/null; then "
                      "magick png:- xwd:-; else convert png:- xwd:-; fi",
                      (char *)nullptr);
            } else if (persist) {
                execlp("gnuplot", "gnuplot", "-d", "-persist", "-e", checkDisplay,
                       "-", (char *)nullptr);
            } else if (output < 0) {
                execlp("gnuplot", "gnuplot", "-d", "-e", checkDisplay, "-", (char *)nullptr);
            } else {
                execlp("gnuplot", "gnuplot", "-d", (char *)nullptr);
            }
            perror("Cannot start gnuplot (check PATH)");
            _exit(127);
        }
        close(sockets[1]);
        if (child < 0) {
            perror("Cannot start gnuplot");
            close(sockets[0]);
            return false;
        }
        fd = sockets[0];
        return true;
    }

    bool sendFrame(const string &frame) {
        size_t offset = 0;
        while (offset < frame.size()) {
            ssize_t n = send(fd, frame.data()+offset, frame.size()-offset, MSG_NOSIGNAL);
            if (n < 0 && errno == EINTR) continue;
            if (n <= 0) {
                perror("Cannot send data to gnuplot");
                return false;
            }
            offset += n;
        }
        return true;
    }

    bool running() const { return fd >= 0; }

    bool finish() {
        if (fd < 0) return true;
        close(fd);
        fd = -1;
        int status;
        while (waitpid(child, &status, 0) < 0) {
            if (errno == EINTR) continue;
            perror("Cannot wait for gnuplot");
            return false;
        }
        return WIFEXITED(status) && WEXITSTATUS(status) == 0;
    }

private:
    int fd = -1;
    pid_t child = -1;
};

Gnuplot live;

// Gnuplot single-quoted literals use doubled quotes. Keep every label on
// one command line, even when the comment came from the command line.
string literal(const string &text) {
    string result = "'";
    for (unsigned char c : text) {
        if (c == '\'') result += '\'';
        result += c < ' ' ? ' ' : c;
    }
    return result + "'";
}

const char *colour(int index, bool white) {
    static const char *dark[] = {
        "#101721", "#ebf1fa", "#42bfaf", "#75dcff", "#ff9973", "#f9d267",
        "#bc89fa", "#f4f7ff", "#98ce63", "#d8fa84", "#7faeff", "#ff7fad"
    };
    static const char *light[] = {
        "#ffffff", "#172839", "#189684", "#1253a0", "#df6841", "#952650",
        "#8b53be", "#162436", "#86a82b", "#40640b", "#255ba5", "#db4585"
    };
    if (index >= 12) index = 2 + (index-2)%10;
    if (index < 0) index = 1;
    return white ? light[index] : dark[index];
}

string terminalFor(const string &ext) {
    if (ext == "png" || ext == "xwd") return "pngcairo";
    if (ext == "ps") return "postscript color solid";
    if (ext == "pdf") return "pdfcairo";
    if (ext == "gif" || ext == "svg") return ext;
    return "";
}
} // namespace

vector<PlotArea> PlotArea::panels;

bool PlotArea::setPopulation(int count) {
    if (count < 1 || count > 6) return false;
    panels.assign(count, PlotArea());
    return true;
}

int PlotArea::getPopulation() { return panels.size(); }
PlotArea *PlotArea::getPlotArea(int index) { return &panels.at(index); }

void PlotArea::setTitle(const string &name) { title = name; }

void PlotArea::clear() {
    series.clear();
    contours.clear();
    logY = false;
}

void PlotArea::setAxisX(const string &label, float max, float min, bool autoscale) {
    clear();
    xAxis = {label, min, max, autoscale};
}

void PlotArea::setAxisY(const string &label, float max, float min, bool autoscale) {
    yAxis = {label, min, max, autoscale};
}

void PlotArea::addSeries(int n, const float *x, const float *y, int colour, bool lines) {
    if (n <= 0) return;
    series.push_back({lines && n > 1, colour, {x, x+n}, {y, y+n}});
}

void PlotArea::plotLine(int n, const float *x, const float *y, int colour) {
    addSeries(n, x, y, colour, true);
}

void PlotArea::plotPoints(int n, const float *x, const float *y, int colour) {
    addSeries(n, x, y, colour, false);
}

void PlotArea::plotLogLine(int n, const float *x, const float *y, int colour) {
    logY = true;
    plotLine(n, x, y, colour);
}

void PlotArea::plotLogPoints(int n, const float *x, const float *y, int colour) {
    logY = true;
    plotPoints(n, x, y, colour);
}

void PlotArea::drawContours(float **data, int len1, int len2,
                            int min1, int min2, int max1, int max2,
                            float off1, float off2, float sca1, float sca2) {
    clear();
    ostringstream grid;
    for (int i=max(0, min1); i<=min(max1, len1-1); ++i) {
        for (int j=max(0, min2); j<=min(max2, len2-1); ++j)
            grid << off1+i*sca1 << ' ' << off2+j*sca2 << ' ' << data[i][j] << '\n';
        grid << '\n';
    }
    contours = grid.str();
}

void PlotArea::draw(ostream &out, bool white) const {
    const char *ink = colour(1, white);
    out << "unset logscale\n"
        << "set title " << literal(title) << " textcolor rgb '" << ink << "'\n";
    if (logY) out << "set logscale y\n";
    auto axis = [&](char name, const Axis &a) {
        out << "set " << name << "label " << literal(a.label)
            << " textcolor rgb '" << ink << "'\n"
            << "set " << name << "range [";
        if (a.autoscale || !isfinite(a.min) || !isfinite(a.max) ||
            a.min == a.max || (logY && name == 'y' && a.min <= 0))
            out << "*:*";
        else
            out << a.min << ':' << a.max;
        out << "]\n";
    };
    axis('x', xAxis);
    axis('y', yAxis);

    if (!contours.empty()) {
        out << "$grid << EOD\n" << contours << "EOD\n"
            << "set view map\nset contour base\nunset surface\n"
            << "set cntrparam levels incremental 0.1,0.1,2\n"
            << "splot $grid using 1:2:3 with lines\n"
            << "set surface\nunset contour\n";
        return;
    }
    if (series.empty()) {
        // A model can still be calculating, or a receiver waiting for data.
        out << "set multiplot next\n";
        return;
    }

    // Inline '-' input is unavailable in multiplot. Reuse named data
    // blocks, replacing their contents on each panel and each redraw.
    for (size_t i=0; i<series.size(); ++i) {
        const Series &s = series[i];
        out << "$trace" << i << " << EOD\n";
        for (size_t j=0; j<s.x.size(); ++j)
            out << s.x[j] << ' ' << s.y[j] << '\n';
        out << "EOD\n";
    }
    out << "plot ";
    for (size_t i=0; i<series.size(); ++i) {
        const Series &s = series[i];
        if (i) out << ", ";
        out << "$trace" << i << " using 1:2 with "
            << (s.lines ? "lines lw 1.6" : "points pt 7 ps (GPVAL_TERM eq 'x11' ? 0.75 : 0.32)")
            << " lc rgb '" << colour(s.colour, white) << "'";
    }
    out << '\n';
}

string PlotArea::figure(const string &terminal, const string &comment,
                        bool white, const string &windowTitle) {
    const int count = getPopulation();
    const int rows = count <= 3 ? count : 2;
    const int cols = (count+rows-1)/rows;
    const int width = cols == 1 ? 1100 : 1320;
    const int height = rows == 1 ? 520 : rows == 2 ? 740 : 960;
    const char *ink = colour(1, white);
    const char *background = colour(0, white);
    ostringstream out;
    out.imbue(locale::classic());
    out << setprecision(9);
    if (terminal.empty() && !windowTitle.empty()) {
        // Respect GNUTERM and the local gnuplot build's default display.
        // Set the initial size only once so users can arrange live windows.
        for (const char *term : {"qt", "wxt", "x11"})
            out << "if (GPVAL_TERM eq '" << term << "') set terminal " << term
                << " 0 title " << literal(windowTitle)
                << " size " << width << ',' << min(800,height)
                << " noenhanced background '" << background << "' noraise\n";
    } else if (!terminal.empty()) {
        out << "set terminal " << terminal;
        if (terminal == "pdfcairo")
            out << " size " << width/100.0 << "in," << height/100.0 << "in";
        else if (terminal.find("postscript") == string::npos)
            out << " size " << width << ',' << height;
        out << " noenhanced background '" << background << "'\n";
    }

    out << "unset key\nset border lc rgb '" << ink << "'\n"
        << "set tics out nomirror textcolor rgb '" << ink << "'\n"
        << "set grid back lc rgb '" << (white ? "#dce3ea" : "#31404f") << "'\n";
    if (count > 1) out << "set lmargin 14\nset rmargin 3\n";
    out << "set multiplot layout " << rows << ',' << cols << " columnsfirst";
    if (!comment.empty())
        out << " title " << literal(comment) << " textcolor rgb '" << ink << "'";
    out << '\n';
    // Some X11 drivers ignore the terminal background. Paint the canvas
    // once per frame, including any caption it would otherwise cover.
    bool paint = terminal.empty();
    for (const PlotArea &panel : panels) {
        const bool first = paint && (!panel.series.empty() || !panel.contours.empty());
        if (first) {
            out << "if (GPVAL_TERM eq 'x11') set object 1 rect from screen 0,0 "
                   "to screen 1,1 behind fc rgb '" << background << "' fs solid 1 noborder\n";
            if (!comment.empty())
                out << "if (GPVAL_TERM eq 'x11') set label 1 " << literal(comment)
                    << " at screen 0.5,0.98 center tc rgb '" << ink << "'\n";
        }
        panel.draw(out, white);
        if (first) {
            out << "if (GPVAL_TERM eq 'x11') unset object 1\n";
            if (!comment.empty()) out << "if (GPVAL_TERM eq 'x11') unset label 1\n";
            paint = false;
        }
    }
    out << "unset multiplot\n";
    return out.str();
}

bool PlotArea::update(const string &windowTitle) {
    if (panels.empty()) return false;
    bool first = !live.running();
    if (first && !live.start(-1, false)) return false;
    return live.sendFrame(figure("", "", false, first ? windowTitle : ""));
}

bool PlotArea::finishLive() { return live.finish(); }

bool PlotArea::render(const string &filename, const string &comment, bool white,
                      const string &windowTitle) {
    if (panels.empty()) return false;
    size_t dot = filename.find_last_of('.');
    string ext = dot == string::npos ? "" : filename.substr(dot+1);
    for (char &c : ext) c = tolower(static_cast<unsigned char>(c));
    const string terminal = terminalFor(ext);
    if (!filename.empty() && terminal.empty()) {
        cerr << "Unsupported plot filename '" << filename
             << "'. Use .png, .ps, .pdf, .svg, .gif or .xwd.\n";
        return false;
    }
    // gnuplot writes to stdout. Never interpolate paths into its commands.
    // Commit a file only after the entire figure was successfully rendered.
    string temporary = filename + ".XXXXXX";
    int output = -1;
    if (!filename.empty()) {
        output = mkstemp(&temporary[0]);
        if (output < 0) {
            perror(filename.c_str());
            return false;
        }
    }
    Gnuplot gp;
    bool ok = gp.start(output, filename.empty(), ext == "xwd");
    if (ok) ok = gp.sendFrame(figure(terminal, comment, white, windowTitle));
    if (!gp.finish()) ok = false;
    if (output >= 0) {
        if (lseek(output, 0, SEEK_END) <= 0) ok = false;
        if (close(output) < 0) ok = false;
        if (ok && rename(temporary.c_str(), filename.c_str()) < 0) {
            perror(filename.c_str());
            ok = false;
        }
        if (!ok) unlink(temporary.c_str());
    }
    if (!ok) cerr << "gnuplot could not render the figure\n";
    return ok;
}
