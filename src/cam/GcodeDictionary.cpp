// Diccionario de comandos de código G (ver GcodeDictionary.h). Los textos están en inglés: la interfaz los traduce.
#include "cam/GcodeDictionary.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <sstream>

#include "cam/generated/GcodeUsage.h"

namespace flatcam {

namespace {

std::string upper(std::string_view s) {
    std::string r(s);
    for (char& c : r) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return r;
}

std::vector<std::string> split(const char* s) {
    std::vector<std::string> v;
    std::istringstream in(s);
    for (std::string w; in >> w;) v.push_back(w);
    return v;
}

GcodeParam P(const char* letter, const char* name, const char* desc, bool optional = true, const char* example = "") {
    return GcodeParam{letter, name, desc, optional, false, example};
}
GcodeParam Arg(const char* letter, const char* name, const char* desc, bool optional = false, const char* example = "") {
    return GcodeParam{letter, name, desc, optional, true, example};
}

// Descripciones que se repiten en varios comandos (así cada texto se traduce una sola vez).
const char* kTargetX = "Target position on the X axis (absolute or relative, depending on G90/G91). If omitted, X does not move.";
const char* kTargetY = "Target position on the Y axis (absolute or relative, depending on G90/G91). If omitted, Y does not move.";
const char* kTargetZ = "Target position on the Z axis (absolute or relative, depending on G90/G91). If omitted, Z does not move.";
const char* kFeed = "Feed rate: the speed of the move, in units per minute (mm/min or in/min). It stays active for the following moves.";

}  // namespace

std::string GcodeDictionary::canonical(std::string_view word) {
    std::string w = upper(word);
    while (!w.empty() && (w.back() == ';' || std::isspace(static_cast<unsigned char>(w.back())))) w.pop_back();
    if (w.rfind(";;^", 0) == 0) return "^" + w.substr(3);
    if (w.size() >= 2 && (w[0] == 'G' || w[0] == 'M') && std::isdigit(static_cast<unsigned char>(w[1]))) {
        size_t i = 1;
        while (i < w.size() && std::isdigit(static_cast<unsigned char>(w[i]))) ++i;
        const int n = std::atoi(w.substr(1, i - 1).c_str());
        std::string rest = (i < w.size() && w[i] == '.') ? w.substr(i) : std::string();
        return std::string(1, w[0]) + std::to_string(n) + rest;
    }
    if (!w.empty() && w[0] == '@') {
        std::string r = "@";
        for (size_t k = 1; k < w.size(); ++k) r += static_cast<char>(std::tolower(static_cast<unsigned char>(w[k])));
        return r;
    }
    // Letras (y ! ^ _) sin el valor que las sigue: `T1` -> `T`, `FASTABS` -> `FASTABS`, `!MC1` -> `!MC`.
    size_t i = 0;
    while (i < w.size() && (std::isalpha(static_cast<unsigned char>(w[i])) || w[i] == '!' || w[i] == '^' || w[i] == '_')) ++i;
    if (i < w.size() && w[0] == 'Z' && w.find(',') != std::string::npos) return "RZ";
    return w.substr(0, i);
}

GcodeDictionary::GcodeDictionary() {
    auto add = [this](const char* id, const char* spellings, const char* group, const char* title, const char* summary,
                      const char* detail, const char* syntax, const char* example, std::vector<GcodeParam> params) {
        GcodeCommand c;
        c.id = id;
        c.spellings = split(spellings);
        c.group = group;
        c.title = title;
        c.summary = summary;
        c.detail = detail;
        c.syntax = syntax;
        c.example = example;
        c.params = std::move(params);
        commands_.push_back(std::move(c));
    };

    // ---- Motion
    add("G0", "G00 G0", "Motion", "Rapid move",
        "Moves the tool at maximum speed to a new position, without cutting.",
        "Rapid positioning. The machine travels to the position given by the X, Y and Z coordinates as fast as it can; it is "
        "used to go from one cut to the next, never to cut. The new coordinates can be absolute or relative, depending on the "
        "active mode (G90 or G91). Axes that are not written keep their position. Most controllers ignore the feed rate in "
        "this move; the Marlin and Repetier postprocessors still write F so that the firmware knows the speed to use.",
        "G00 X Y Z", "G00 X10.5 Y-3.2",
        {P("X", "X position", kTargetX, true, "10.5"), P("Y", "Y position", kTargetY, true, "-3.2"),
         P("Z", "Z position", kTargetZ, true, "2.0"),
         P("F", "Feed rate", "Speed for the move. Marlin and Repetier write it on every rapid; other controllers ignore it.", true, "1500")});
    add("G1", "G01 G1", "Motion", "Linear move",
        "Moves in a straight line to a new position at the given feed rate (the cutting move).",
        "Movement along a straight path from the current position to a new position marked by the X, Y and Z coordinates. The "
        "new coordinate can be absolute or relative, depending on the active mode (G90 or G91). This is the command that really "
        "cuts, engraves or draws: the tool moves at the feed rate F. Axes that are not written keep their position. In the "
        "laser postprocessors the laser burns while it is on (M3/M4) and a G01 is running.",
        "G01 X Y Z F", "G01 X1.6201 Y-2.9507 F500.00",
        {P("X", "X position", kTargetX, true, "1.6201"), P("Y", "Y position", kTargetY, true, "-2.9507"),
         P("Z", "Z position", kTargetZ, true, "-0.5"), P("F", "Feed rate", kFeed, true, "500")});
    add("G2", "G02 G2", "Motion", "Clockwise arc",
        "Cuts an arc clockwise from the current position to the end point.",
        "Circular interpolation, clockwise, in the plane chosen with G17 (XY), G18 (XZ) or G19 (YZ). The end point is given "
        "with X, Y and Z. The center is given either with I, J and K (offsets from the start point to the center) or with R, the "
        "radius. If the end point equals the start point and I/J are used, the move is a complete circle. FlatCAM does not "
        "write arcs (it breaks them into short straight moves), but the editor and the simulator understand them.",
        "G02 X Y I J F", "G02 X5 Y0 I2.5 J0 F300",
        {P("X", "X end point", "X coordinate of the end of the arc (absolute or relative, depending on G90/G91).", true, "5"),
         P("Y", "Y end point", "Y coordinate of the end of the arc (absolute or relative, depending on G90/G91).", true, "0"),
         P("Z", "Z end point", "Z coordinate of the end of the arc. If it differs from the start, the arc becomes a helix.", true, "0"),
         P("I", "I offset", "Distance on X from the start point to the center of the arc.", true, "2.5"),
         P("J", "J offset", "Distance on Y from the start point to the center of the arc.", true, "0"),
         P("K", "K offset", "Distance on Z from the start point to the center of the arc (used in the XZ and YZ planes).", true, "0"),
         P("R", "Radius", "Radius of the arc, used instead of I/J/K. A negative radius selects the longer arc.", true, "2.5"),
         P("F", "Feed rate", kFeed, true, "300")});
    add("G3", "G03 G3", "Motion", "Counterclockwise arc",
        "Cuts an arc counterclockwise from the current position to the end point.",
        "Circular interpolation, counterclockwise. It works exactly like G02 but in the opposite direction: the plane comes "
        "from G17/G18/G19, the end point from X, Y and Z, and the center from I, J, K or from the radius R.",
        "G03 X Y I J F", "G03 X0 Y5 I0 J2.5 F300",
        {P("X", "X end point", "X coordinate of the end of the arc (absolute or relative, depending on G90/G91).", true, "0"),
         P("Y", "Y end point", "Y coordinate of the end of the arc (absolute or relative, depending on G90/G91).", true, "5"),
         P("Z", "Z end point", "Z coordinate of the end of the arc. If it differs from the start, the arc becomes a helix.", true, "0"),
         P("I", "I offset", "Distance on X from the start point to the center of the arc.", true, "0"),
         P("J", "J offset", "Distance on Y from the start point to the center of the arc.", true, "2.5"),
         P("K", "K offset", "Distance on Z from the start point to the center of the arc (used in the XZ and YZ planes).", true, "0"),
         P("R", "Radius", "Radius of the arc, used instead of I/J/K. A negative radius selects the longer arc.", true, "2.5"),
         P("F", "Feed rate", kFeed, true, "300")});
    add("G4", "G04 G4", "Motion", "Dwell",
        "Waits for the given time before running the next command.",
        "Pauses the program without stopping the spindle. FlatCAM writes it after switching the spindle on, so that the "
        "spindle (or the laser) reaches its speed before the tool starts to cut. The unit of P depends on the controller: "
        "seconds in GRBL, LinuxCNC and Mach3; milliseconds in Marlin and Repetier.",
        "G04 P", "G04 P1",
        {P("P", "Time", "Duration of the pause: seconds in GRBL, LinuxCNC and Mach3; milliseconds in Marlin and Repetier.", false, "1")});

    // ---- Units and modes
    add("G17", "G17", "Units and modes", "XY plane",
        "Selects the XY plane for arcs.",
        "Chooses the plane in which arcs (G02/G03) are drawn: the XY plane, which is the normal one for a PCB seen from above. "
        "G18 selects XZ and G19 selects YZ.", "G17", "G17", {});
    add("G18", "G18", "Units and modes", "XZ plane", "Selects the XZ plane for arcs.",
        "Chooses the XZ plane for arcs (G02/G03). FlatCAM does not write it.", "G18", "G18", {});
    add("G19", "G19", "Units and modes", "YZ plane", "Selects the YZ plane for arcs.",
        "Chooses the YZ plane for arcs (G02/G03). FlatCAM does not write it.", "G19", "G19", {});
    add("G20", "G20", "Units and modes", "Inches",
        "From here on, all values are in inches.",
        "Sets the units of every coordinate, feed rate and offset to inches. FlatCAM writes it in the header when the job "
        "uses inches. Use G21 for millimetres.", "G20", "G20", {});
    add("G21", "G21", "Units and modes", "Millimetres",
        "From here on, all values are in millimetres.",
        "Sets the units of every coordinate, feed rate and offset to millimetres. FlatCAM writes it in the header when the "
        "job uses millimetres. Use G20 for inches.", "G21", "G21", {});
    add("G71", "G71", "Units and modes", "Millimetres (ISEL)",
        "ISEL controllers: selects metric units.",
        "Selects metric units on ISEL controllers; it plays the role that G21 has on other controllers.", "G71", "G71", {});
    add("G90", "G90", "Units and modes", "Absolute mode",
        "Coordinates are positions measured from the work origin.",
        "In absolute mode every X, Y and Z is a position measured from the work origin (the zero of the job). It is the "
        "normal mode in FlatCAM output and it is written in the header. Use G91 for relative moves.", "G90", "G90", {});
    add("G91", "G91", "Units and modes", "Relative mode",
        "Coordinates are distances from the current position.",
        "In relative (incremental) mode every X, Y and Z is a distance from the current position. FlatCAM does not write "
        "it, but the editor and the simulator understand it. Use G90 to go back to absolute mode.", "G91", "G91", {});
    add("G91.1", "G91.1", "Units and modes", "Relative arc centers",
        "The I, J and K offsets of arcs are measured from the start point of the arc.",
        "Selects incremental arc centers: I, J and K are offsets from the start of the arc (the usual convention). It "
        "is written in the header by the Berta_CNC postprocessor.", "G91.1", "G91.1", {});
    add("G94", "G94", "Units and modes", "Feed per minute",
        "The feed rate F is in units per minute.", "Selects the feed rate mode in which F means millimetres (or inches) per "
        "minute. It is written in the header of most postprocessors.", "G94", "G94", {});
    add("G64", "G64", "Units and modes", "Continuous path",
        "Blends consecutive moves for a smoother motion.",
        "Continuous path mode: the controller does not stop between moves and rounds the corners within the tolerance P. "
        "Berta_CNC writes it in the header with P0.03.",
        "G64 P", "G64 P0.03",
        {P("P", "Tolerance", "Maximum deviation allowed from the programmed path when blending moves.", true, "0.03")});

    // ---- Coordinate systems
    add("G54", "G54", "Coordinate systems", "Work coordinate system 1",
        "Uses the first stored work offset as the coordinate system.",
        "Selects the work coordinate system 1 (G54 to G59 exist). The coordinates that follow are relative to the offset stored "
        "in the controller for that system. Berta_CNC writes it in the header.", "G54", "G54", {});
    add("G92", "G92", "Coordinate systems", "Set position",
        "Declares that the current position has the given coordinates, without moving.",
        "Redefines the coordinate system so that the point where the tool is now takes the values written in X, Y and Z. "
        "Toolchange_Probe_MACH3 writes G92 Z0 after probing, so that the surface of the board becomes Z zero.",
        "G92 X Y Z", "G92 Z0",
        {P("X", "X value", "The X coordinate that the current position will have.", true, "0"),
         P("Y", "Y value", "The Y coordinate that the current position will have.", true, "0"),
         P("Z", "Z value", "The Z coordinate that the current position will have.", true, "0")});

    // ---- Probing
    add("G31", "G31", "Probing", "Probe move (Mach3)",
        "Moves toward the target until the probe input switches, then stops.",
        "Straight move that stops as soon as the probe (for example the contact with the copper) is triggered. The position of "
        "the contact is saved by the controller. Toolchange_Probe_MACH3 uses it to measure the height of the new tool.",
        "G31 Z F", "G31 Z-0.02 F75",
        {P("Z", "Z limit", "Lowest Z the probe is allowed to reach; if there is no contact before it, the move ends there.", false, "-0.02"),
         P("F", "Feed rate", "Probing speed.", true, "75")});
    add("G38.2", "G38.2", "Probing", "Probe toward the workpiece",
        "Moves toward the target and stops on contact; it is an error if there is no contact.",
        "Straight probing move used by the auto-leveling tool of FlatCAM (GRBL, LinuxCNC and Mach). The move stops when the "
        "probe closes the circuit and the alarm is raised if the target is reached without contact.",
        "G38.2 Z F", "G38.2 Z-3 F50",
        {P("X", "X target", "X coordinate to move toward.", true, "0"), P("Y", "Y target", "Y coordinate to move toward.", true, "0"),
         P("Z", "Z target", "Z coordinate to move toward.", false, "-3"), P("F", "Feed rate", "Probing speed.", true, "50")});

    // ---- Spindle and tool
    add("M3", "M03 M3", "Spindle and tool", "Spindle on (clockwise)",
        "Starts the spindle clockwise or, in a laser, switches the laser on.",
        "Starts the spindle clockwise at the speed S. With the laser postprocessors (GRBL_laser, Z_laser, Marlin_laser_*) the "
        "same command switches the laser on with the power S. The simulator draws the cut only while it is on.",
        "M03 S", "M03 S1000",
        {P("S", "Speed or power", "Spindle speed in RPM or, for a laser, the power (range depends on the controller, for example 0 to 1000).", true, "1000")});
    add("M4", "M04 M4", "Spindle and tool", "Spindle on (counterclockwise)",
        "Starts the spindle counterclockwise (in GRBL, laser in dynamic power mode).",
        "Starts the spindle counterclockwise at the speed S. In GRBL 1.1 it switches the laser on in dynamic power mode, "
        "where the power follows the speed of the machine.",
        "M04 S", "M04 S1000",
        {P("S", "Speed or power", "Spindle speed in RPM or, for a laser, the power.", true, "1000")});
    add("M5", "M05 M5", "Spindle and tool", "Spindle off",
        "Stops the spindle or switches the laser off.",
        "Stops the spindle (or switches the laser off). FlatCAM writes it before every tool change and at the end of the job.",
        "M05", "M05", {});
    add("M6", "M06 M6", "Spindle and tool", "Tool change",
        "Asks the machine to change to the tool selected with T.",
        "Tool change. The tool is chosen with T (T1 M6). Depending on the controller the machine stops and waits for the "
        "operator, or runs its automatic changer. FlatCAM moves to the tool change height first and writes M0 after it when "
        "the controller has to wait for you.", "T M06", "T1 M06", {});
    add("T", "T", "Spindle and tool", "Select tool",
        "Selects the tool with the given number.",
        "Selects the tool number n. The tool is not installed until a tool change (M6) is run. FlatCAM numbers the tools "
        "1, 2, 3... in the order of the tool table.",
        "T n", "T1",
        {Arg("n", "Tool number", "Number of the tool to select.", false, "1")});
    add("F", "F", "Spindle and tool", "Feed rate",
        "Sets the feed rate for the moves that follow.",
        "A line with only F sets the feed rate used by the following G01/G02/G03 moves. It is the value of the feed in "
        "units per minute.", "F n", "F75.00",
        {Arg("n", "Feed rate", "Speed in units per minute.", false, "75")});
    add("S", "S", "Spindle and tool", "Spindle speed",
        "Sets the spindle speed or laser power.",
        "Sets the speed of the spindle (or the power of the laser) for the next time it is started with M3 or M4.", "S n", "S1000",
        {Arg("n", "Speed or power", "Spindle speed in RPM or laser power.", false, "1000")});

    // ---- Laser and fan
    add("M106", "M106", "Laser and fan", "Fan on (laser power)",
        "Marlin and Repetier: switches the fan output on; the laser postprocessors use it as the laser.",
        "Switches the fan output on with the speed S (0 to 255). The Marlin_laser_FAN_pin and Repetier postprocessors "
        "connect the laser or the spindle to this output.",
        "M106 S", "M106 S255",
        {P("S", "Power", "Fan or laser power, from 0 to 255.", true, "255")});
    add("M107", "M107", "Laser and fan", "Fan off",
        "Marlin and Repetier: switches the fan output off.",
        "Switches the fan output off, that is, the laser or the spindle connected to it.", "M107", "M107", {});

    // ---- Program control
    add("M0", "M00 M0", "Program control", "Program stop",
        "Stops the program until the operator continues it.",
        "Unconditional pause. FlatCAM writes it after a tool change (and after probing) so that the machine waits until you "
        "have changed the tool; press the resume button of the controller to continue.", "M00", "M00", {});
    add("M1", "M01 M1", "Program control", "Optional stop",
        "Stops the program only if the controller has the optional stop switch on.",
        "Like M00, but the machine only stops if the \"optional stop\" option is enabled in the controller. ISEL_CNC writes it "
        "after a tool change.", "M01", "M01", {});
    add("M2", "M02 M2", "Program control", "End of program",
        "Ends the program.",
        "Ends the program and leaves the machine in its final state. FlatCAM writes the end-of-program code from the "
        "preferences (cncjob_footer) at the end of the file.", "M02", "M02", {});
    add("M30", "M30", "Program control", "End of program and rewind",
        "Ends the program and returns to its beginning.",
        "Ends the program and rewinds it to the first line, ready to run again. Berta_CNC writes it as the last command.",
        "M30", "M30", {});
    add("M84", "M84", "Program control", "Disable the motors",
        "Marlin and Repetier: switches the stepper motors off.",
        "Disables the stepper motors so that the axes can be moved by hand. Repetier writes it before asking to change the tool.",
        "M84", "M84", {});
    add("M110", "M110", "Program control", "Set the line number",
        "Sets the number of the current line.",
        "Tells the firmware that the current line has the number N, so that the line numbering restarts. Berta_CNC writes it "
        "in the header.", "M110 N", "M110 N0",
        {P("N", "Line number", "The number the current line takes.", true, "0")});
    add("M111", "M111", "Program control", "Set the debug level",
        "Sets which debug messages the firmware sends.",
        "Sets the debug level of the firmware (a number whose bits select the kinds of messages). Berta_CNC writes it at the "
        "end of the program.", "M111 S", "M111 S0",
        {P("S", "Level", "The debug level.", true, "0")});
    add("M400", "M400", "Program control", "Wait for the moves to finish",
        "Waits until all the planned moves have been run.",
        "Marlin queues the moves ahead of time. M400 waits until the queue is empty, so that the following command (for example "
        "switching the spindle off) happens when the tool has really stopped moving.", "M400", "M400", {});
    add("@pause", "@pause", "Host", "Host pause (Repetier)",
        "Asks the host program to pause and shows the text to the operator.",
        "Command for the host program (Repetier-Host or Repetier-Server): the job stops and the text is shown. FlatCAM uses it "
        "to ask you to change the tool.", "@pause text", "@pause Change to tool T1 with Tool Dia = 1.2000",
        {Arg("text", "Message", "The message for the operator.", false, "Change tool")});

    // ---- HPGL
    add("IN", "IN;", "HPGL", "Initialize",
        "Starts the plotter: resets it to its default state.", "First instruction of an HPGL file: it initializes the plotter and "
        "puts all the settings in their default values.", "IN;", "IN;", {});
    add("SP", "SP", "HPGL", "Select pen",
        "Selects the pen (tool) with the given number.", "Selects the pen n; SP0 puts the pen away. FlatCAM uses one pen "
        "per tool.", "SP n;", "SP1;", {Arg("n", "Pen number", "The pen to pick up.", false, "1")});
    add("PU", "PU;", "HPGL", "Pen up", "Lifts the pen.", "Lifts the pen so that the moves that follow do not draw (or cut).",
        "PU;", "PU;", {});
    add("PD", "PD;", "HPGL", "Pen down", "Lowers the pen.", "Lowers the pen so that the moves that follow draw (or cut).",
        "PD;", "PD;", {});
    add("PA", "PA", "HPGL", "Plot absolute",
        "Moves the pen to the absolute coordinates X, Y.",
        "Moves the pen to the point (x, y) measured from the origin of the plotter, drawing if the pen is down. The values "
        "are in plotter units of 0.025 mm (40 per millimetre).",
        "PA x,y;", "PA60.0000,-90.0000;",
        {Arg("x", "X position", "Absolute X coordinate in plotter units (0.025 mm).", false, "60"),
         Arg("y", "Y position", "Absolute Y coordinate in plotter units (0.025 mm).", false, "-90")});

    // ---- Roland
    add("^IN", ";;^IN;", "Roland", "Initialize (Roland)",
        "Starts the Roland machine in RML-1 mode.",
        "First line of a Roland RML-1 program: it resets the machine to its default state.", ";;^IN;", ";;^IN;", {});
    add("^PA", "^PA;", "Roland", "Absolute mode (Roland)",
        "Selects absolute coordinates.", "Selects absolute positioning for the moves that follow (RML-1).", "^PA;", "^PA;", {});
    add("V", "V", "Roland", "Speed (Roland)",
        "Sets the speed of the moves that follow, in millimetres per second.",
        "Sets the velocity of the moves that follow, in mm/s. FlatCAM converts the feed rate of the job to this unit.",
        "V n;", "V15.0;", {Arg("n", "Speed", "Speed in mm/s.", false, "15")});
    add("RZ", "Z", "Roland", "Move to X, Y, Z (Roland)",
        "Moves to the given absolute point with the current speed.",
        "Moves the tool to the point (x, y, z) in units of 0.025 mm (40 per millimetre). It is used for every move: "
        "rapids, plunges and cuts; only the speed changes (V).",
        "Z x,y,z;", "Z60.0,-90.0,80.0;",
        {Arg("x", "X position", "Absolute X coordinate in 0.025 mm units.", false, "60"),
         Arg("y", "Y position", "Absolute Y coordinate in 0.025 mm units.", false, "-90"),
         Arg("z", "Z position", "Absolute Z coordinate in 0.025 mm units.", false, "80")});
    add("!MC", "!MC", "Roland", "Motor control (Roland)",
        "Switches the spindle motor on (1) or off (0).", "Controls the spindle of the Roland machine: !MC1 switches it on and "
        "!MC0 switches it off.", "!MC n;", "!MC1;",
        {Arg("n", "State", "1 to switch the spindle on, 0 to switch it off.", false, "1")});

    // ---- ISEL
    add("IMF_PBL", "IMF_PBL", "ISEL", "Program header (ISEL)",
        "First line of an ISEL ICP program.", "Header of the ISEL IMF programs: it is followed by the name of the program.",
        "IMF_PBL name", "IMF_PBL flatcam", {Arg("name", "Name", "Name of the program.", false, "flatcam")});
    add("FASTABS", "FASTABS", "ISEL", "Rapid move (ISEL)",
        "Moves quickly to the absolute position.",
        "Rapid absolute move of the ISEL controller. The coordinates are in micrometres (1500 means 1.5 mm).",
        "FASTABS X Y Z", "FASTABS X1500 Y-2250",
        {P("X", "X position", "Absolute X coordinate in micrometres.", true, "1500"),
         P("Y", "Y position", "Absolute Y coordinate in micrometres.", true, "-2250"),
         P("Z", "Z position", "Absolute Z coordinate in micrometres.", true, "2000")});
    add("MOVEABS", "MOVEABS", "ISEL", "Feed move (ISEL)",
        "Moves in a straight line to the absolute position at the current speed.",
        "Working move of the ISEL controller, at the speed set with VEL. The coordinates are in micrometres.",
        "MOVEABS X Y Z", "MOVEABS X1500 Y-2250",
        {P("X", "X position", "Absolute X coordinate in micrometres.", true, "1500"),
         P("Y", "Y position", "Absolute Y coordinate in micrometres.", true, "-2250"),
         P("Z", "Z position", "Absolute Z coordinate in micrometres.", true, "-4500")});
    add("VEL", "VEL", "ISEL", "Speed (ISEL)", "Sets the speed of the MOVEABS moves.",
        "Sets the feed speed for the working moves, in micrometres per second.", "VEL n", "VEL 1666",
        {Arg("n", "Speed", "Speed in micrometres per second.", false, "1666")});
    add("SPINDLE", "SPINDLE", "ISEL", "Spindle (ISEL)", "Switches the spindle on, with its direction and speed, or off.",
        "Controls the spindle: SPINDLE CW RPMn starts it clockwise at n revolutions per minute, SPINDLE CCW starts it "
        "counterclockwise and SPINDLE OFF stops it.", "SPINDLE CW RPM", "SPINDLE CW RPM1000",
        {P("CW", "Clockwise", "Start the spindle clockwise.", true), P("CCW", "Counterclockwise", "Start the spindle counterclockwise.", true),
         P("OFF", "Off", "Stop the spindle.", true), P("RPM", "Speed", "Spindle speed in revolutions per minute.", true, "1000")});
    add("WAIT", "WAIT", "ISEL", "Wait (ISEL)", "Waits for the given time.",
        "Pauses the program, for example to let the spindle reach its speed. The time is in milliseconds.", "WAIT n", "WAIT 1000",
        {Arg("n", "Time", "Duration in milliseconds.", false, "1000")});
    add("GETTOOL", "GETTOOL", "ISEL", "Pick up a tool (ISEL)", "Takes the tool with the given number from the tool holder.",
        "Asks the machine to pick up the tool number n.", "GETTOOL n", "GETTOOL 1",
        {Arg("n", "Tool number", "Number of the tool to pick up.", false, "1")});
    add("WPCLEAR", "WPCLEAR", "ISEL", "Clear the work offset (ISEL)", "Cancels the work-piece offset.",
        "Removes the work-piece offset, so that the coordinates are measured from the origin of the machine again.", "WPCLEAR", "WPCLEAR", {});
    add("PROGEND", "PROGEND", "ISEL", "End of program (ISEL)", "Ends the ISEL program.",
        "Last instruction of an ISEL program: the controller finishes the job and stops.", "PROGEND", "PROGEND", {});

    // ---- Comments
    add("(", "(", "Comments", "Comment in parentheses",
        "Text between parentheses is ignored by the machine.",
        "FlatCAM writes the header of the file (tool diameter, feed rates, ranges...) and many notes as comments between "
        "parentheses.", "(text)", "(TOOL DIAMETER: 1.2 mm)", {});
    add(";", ";", "Comments", "Comment to end of line",
        "Everything after a semicolon is ignored by the machine.",
        "Comment style used by Marlin, Repetier, ISEL ICP and many other controllers: the rest of the line is a comment.",
        ";text", ";TOOL DIAMETER: 1.2 mm", {});

    // Postprocesadores que escriben cada comando (generado a partir de las salidas de referencia).
    for (const auto& u : gcode_usage::kUsage) {
        if (auto it = std::find_if(commands_.begin(), commands_.end(), [&](const GcodeCommand& c) { return c.id == u.id; });
            it != commands_.end())
            it->postprocessors = split(u.postprocessors);
    }
}

const GcodeDictionary& GcodeDictionary::instance() {
    static const GcodeDictionary d;
    return d;
}

std::vector<std::string> GcodeDictionary::groups() const {
    static const char* order[] = {"Motion", "Units and modes", "Coordinate systems", "Probing", "Spindle and tool",
                                  "Laser and fan", "Program control", "Host", "HPGL", "Roland", "ISEL", "Comments"};
    std::vector<std::string> g;
    for (const char* name : order)
        if (std::any_of(commands_.begin(), commands_.end(), [&](const GcodeCommand& c) { return c.group == name; })) g.push_back(name);
    return g;
}

const GcodeCommand* GcodeDictionary::findById(std::string_view id) const {
    for (const GcodeCommand& c : commands_)
        if (c.id == id) return &c;
    return nullptr;
}

const GcodeCommand* GcodeDictionary::find(std::string_view word) const {
    if (word.empty()) return nullptr;
    if (word[0] == '(') return findById("(");
    if (word[0] == ';' && word.rfind(";;^", 0) != 0) return findById(";");
    return findById(canonical(word));
}

const GcodeParam* GcodeDictionary::param(const GcodeCommand& c, char letter) {
    const char u = static_cast<char>(std::toupper(static_cast<unsigned char>(letter)));
    for (const GcodeParam& p : c.params)
        if (!p.positional && p.letter.size() == 1 && p.letter[0] == u) return &p;
    return nullptr;
}

std::vector<const GcodeCommand*> GcodeDictionary::withPrefix(std::string_view prefix) const {
    const std::string p = upper(prefix);
    std::vector<const GcodeCommand*> r;
    for (const GcodeCommand& c : commands_) {
        if (c.id == "(" || c.id == ";") continue;
        for (const std::string& s : c.spellings) {
            if (upper(s).rfind(p, 0) == 0) {
                r.push_back(&c);
                break;
            }
        }
    }
    return r;
}

std::vector<GcodeToken> GcodeDictionary::tokenize(std::string_view line) {
    const GcodeDictionary& d = instance();
    std::vector<GcodeToken> out;
    const int n = static_cast<int>(line.size());
    int i = 0;
    auto add = [&](GcodeToken::Kind k, int start, int len) {
        GcodeToken t;
        t.kind = k;
        t.start = start;
        t.length = len;
        t.text = std::string(line.substr(start, len));
        if (k == GcodeToken::Kind::Command) t.command = d.find(t.text);
        out.push_back(std::move(t));
    };
    auto isNumChar = [](char c) { return std::isdigit(static_cast<unsigned char>(c)) || c == '.' || c == '-' || c == '+'; };
    while (i < n) {
        const char c = line[i];
        if (std::isspace(static_cast<unsigned char>(c))) {
            ++i;
            continue;
        }
        if (c == '(') {
            int j = i + 1;
            while (j < n && line[j] != ')') ++j;
            if (j < n) ++j;
            add(GcodeToken::Kind::Comment, i, j - i);
            i = j;
            continue;
        }
        if (c == ';') {
            if (line.substr(i, 3) == ";;^") {  // Roland: ;;^IN;
                int j = i + 3;
                while (j < n && std::isalpha(static_cast<unsigned char>(line[j]))) ++j;
                if (j < n && line[j] == ';') ++j;
                add(GcodeToken::Kind::Command, i, j - i);
                i = j;
                continue;
            }
            if (i == 0 || std::isspace(static_cast<unsigned char>(line[i - 1]))) {
                add(GcodeToken::Kind::Comment, i, n - i);
                i = n;
                continue;
            }
            ++i;  // ";" pegado a un valor: ya lo consumió el trozo anterior
            continue;
        }
        if (c == '@') {
            int j = i + 1;
            while (j < n && std::isalpha(static_cast<unsigned char>(line[j]))) ++j;
            add(GcodeToken::Kind::Command, i, j - i);
            if (j < n) add(GcodeToken::Kind::Other, j, n - j);  // el mensaje
            i = n;
            continue;
        }
        if (c == '!' || c == '^' || std::isalpha(static_cast<unsigned char>(c)) || c == '_') {
            int j = i + 1;
            while (j < n && (std::isalpha(static_cast<unsigned char>(line[j])) || line[j] == '_')) ++j;
            const int letters = j - i;
            int k = j;
            while (k < n && (isNumChar(line[k]) || line[k] == ',')) ++k;
            if (k < n && line[k] == ';' && k > j) ++k;  // `V15.0;` `Z1,2,3;`
            else if (k < n && line[k] == ';' && letters > 1 && k == j) ++k;  // `PU;`
            const std::string word(line.substr(i, k - i));
            const bool single = letters == 1 && c != '!' && c != '^';
            if (single) {
                const char u = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
                const bool hasComma = word.find(',') != std::string::npos;
                if (u == 'G' || u == 'M' || ((u == 'V' || u == 'Z') && (word.back() == ';' || hasComma)))
                    add(GcodeToken::Kind::Command, i, k - i);
                else
                    add(GcodeToken::Kind::Param, i, k - i);
            } else {
                const bool known = d.find(word) != nullptr;
                add(known ? GcodeToken::Kind::Command : GcodeToken::Kind::Param, i, k - i);
            }
            i = k;
            continue;
        }
        if (isNumChar(c)) {  // valor suelto: argumento por posición (`WAIT 1000`)
            int j = i;
            while (j < n && (isNumChar(line[j]) || line[j] == ',')) ++j;
            if (j < n && line[j] == ';') ++j;
            add(GcodeToken::Kind::Number, i, j - i);
            i = j;
            continue;
        }
        add(GcodeToken::Kind::Other, i, 1);
        ++i;
    }
    // Una línea sin G/M/palabra clave que empieza con T, F o S es ese comando (`T1`, `F75.00`).
    bool anyCommand = false;
    for (const GcodeToken& t : out) anyCommand = anyCommand || t.kind == GcodeToken::Kind::Command;
    if (!anyCommand && !out.empty() && out[0].kind == GcodeToken::Kind::Param) {
        const char u = static_cast<char>(std::toupper(static_cast<unsigned char>(out[0].text[0])));
        if (u == 'T' || u == 'F' || u == 'S') {
            out[0].kind = GcodeToken::Kind::Command;
            out[0].command = d.find(out[0].text);
        }
    } else if (anyCommand) {  // `T1 M06`: la T sigue siendo un comando
        for (GcodeToken& t : out)
            if (t.kind == GcodeToken::Kind::Param && (t.text[0] == 'T' || t.text[0] == 't')) {
                t.kind = GcodeToken::Kind::Command;
                t.command = d.find(t.text);
            }
    }
    return out;
}

const GcodeCommand* GcodeDictionary::governingCommand(const std::vector<std::string>& lines, int index) const {
    if (index < 0 || index >= static_cast<int>(lines.size())) return nullptr;
    bool hasParams = false;
    for (const GcodeToken& t : tokenize(lines[index])) {
        if (t.kind == GcodeToken::Kind::Command && t.command && t.command->id != "T" && t.command->id != "F" && t.command->id != "S")
            return t.command;
        hasParams = hasParams || t.kind == GcodeToken::Kind::Param;
    }
    if (!hasParams) return nullptr;
    for (int k = index - 1; k >= 0; --k)
        for (const GcodeToken& t : tokenize(lines[k]))
            if (t.kind == GcodeToken::Kind::Command && t.command &&
                (t.command->id == "G0" || t.command->id == "G1" || t.command->id == "G2" || t.command->id == "G3"))
                return t.command;
    return nullptr;
}

}  // namespace flatcam
