/**
 * @file ToolPanels.h
 * @brief Encabezado de conveniencia: incluye juntos los paneles de NCC, Paint, Perforación, Corte, PCB a 2 caras e
 * Isolation (las herramientas que se apoyan en la pestaña Herramienta con paneles generados desde el original).
 *
 * No declara nada propio. Sirve a quien necesita crear o recorrer varias herramientas a la vez (por ejemplo la
 * aplicación al instalarlas, como `install_tools` en el original).
 */
#pragma once

#include "gui/tools/CutOutTool.h"
#include "gui/tools/DblSidedTool.h"
#include "gui/tools/DrillingTool.h"
#include "gui/tools/IsolationTool.h"
#include "gui/tools/NccTool.h"
#include "gui/tools/PaintTool.h"
#include "gui/tools/PanelizeTool.h"
#include "gui/tools/InvertTool.h"
#include "gui/tools/CalculatorsTool.h"
#include "gui/tools/CornersTool.h"
#include "gui/tools/ExtractDrillsTool.h"
#include "gui/tools/PunchTool.h"
#include "gui/tools/SubTool.h"
#include "gui/tools/OptimalTool.h"
#include "gui/tools/EtchTool.h"
#include "gui/tools/AlignTool.h"
#include "gui/tools/FiducialsTool.h"
#include "gui/tools/ThievingTool.h"
#include "gui/tools/RulesTool.h"
#include "gui/tools/SolderPasteTool.h"
#include "gui/tools/PcbWizardTool.h"
#include "gui/tools/CalibrationTool.h"
#include "gui/tools/FilmTool.h"
#include "gui/tools/ImageTool.h"
#include "gui/tools/QRCodeTool.h"
#include "gui/tools/ToolInfo.h"
#include "gui/tools/TransformTool.h"
#include "gui/tools/DistanceTool.h"
#include "gui/tools/MoveTool.h"
#include "gui/tools/PropertiesTool.h"
