//-----------------------------------------------------------------------------
// File: fr_ui_menu_draw.h
//
// Desc: UI implementation
//
// Re-Volt (Generic) Copyright (c) Probe Entertainment 1998
// Copyright (c) BirdSentinel
//-----------------------------------------------------------------------------
#ifndef FR_UI_MENU_DRAW_H
#define FR_UI_MENU_DRAW_H

#include "ui/fr_ui_menu.h"

struct object_def;

extern void DrawSpruBox(FLOAT xPos, FLOAT yPos, FLOAT xSize, FLOAT ySize, int col, int trans);
extern void DrawNewSpruBox(FLOAT xPos, FLOAT yPos, FLOAT xSize, FLOAT ySize);
extern void DrawNewSpruOutlineBox(FLOAT xPos, FLOAT yPos, FLOAT xSize, FLOAT ySize);
extern void DrawNewSpruOutlineBox(FLOAT xPos, FLOAT yPos, FLOAT xSize, FLOAT ySize);
extern void DrawMenuImage(D3DTexture* texture, FLOAT xPos, FLOAT yPos, FLOAT xSize, FLOAT ySize);
extern void DrawNewSpruBoxWithTabs(FLOAT xPos, FLOAT yPos, FLOAT xSize, FLOAT ySize);
extern void DrawScale(FLOAT percent, FLOAT xPos, FLOAT yPos, FLOAT xSize, FLOAT ySize);
extern void DrawSliderDataSlider(FLOAT xPos, FLOAT yPos, long value, long min, long max, bool active);

extern void DrawMenuDataInt(FrMenuHeader* menuHeader, MENU* menu, FrMenuItem* menuItem, int itemIndex);
extern void DrawMenuDataOnOff(FrMenuHeader* menuHeader, MENU* menu, FrMenuItem* menuItem, int itemIndex);
extern void DrawMenuDataYesNo(FrMenuHeader* menuHeader, MENU* menu, FrMenuItem* menuItem, int itemIndex);
extern void DrawMenuDataDWORD(FrMenuHeader* menuHeader, MENU* menu, FrMenuItem* menuItem, int itemIndex);
extern void DrawSliderDataLong(FrMenuHeader* menuHeader, MENU* menu, FrMenuItem* menuItem, int itemIndex);
extern void DrawSliderDataULong(FrMenuHeader* menuHeader, MENU* menu, FrMenuItem* menuItem, int itemIndex);
extern void DrawMenuNotImplemented(FrMenuHeader* menuHeader, MENU* menu, FrMenuItem* menuItem, int itemIndex);

extern VOID DrawScreenSpaceQuad(FLOAT sx, FLOAT sy, D3DTexture* pTexture);

extern WCHAR MenuBuffer[256];
extern WCHAR MenuBuffer2[256];

#define MENU_FRAME_WIDTH 20
#define MENU_FRAME_HEIGHT 20

const FLOAT MENU_LEFT_PAD = 20.0f;
const FLOAT MENU_RIGHT_PAD = 20.0f;
// The font's visible ink starts below its origin. Keep compact, balanced
// padding around the visible letters rather than the transparent glyph cell.
const FLOAT MENU_TOP_PAD = 5.0f;
const FLOAT MENU_BOTTOM_PAD = 15.0f;

void FrRequestMenuTitle(const WCHAR* title);
void FrCheckMenuTitleSettled();
void FrResetMenuTitle();

#endif // FR_UI_MENU_DRAW_H
