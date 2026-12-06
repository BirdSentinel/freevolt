//-----------------------------------------------------------------------------
// File: fr_system_configuration_reader.h
//
// Desc:
//
// Copyright (c) BirdSentinel
//-----------------------------------------------------------------------------
#ifndef FR_SYSTEM_CONFIGURATION_READER_H
#define FR_SYSTEM_CONFIGURATION_READER_H

#include "system/fr_system_engine.h"
#include "render/fr_render_models.h"
#include "render/fr_render_particles.h"
#include "physics/fr_physics_collision.h"
#include "physics/fr_physics_rigid_body.h"
#include "physics/fr_physics_wheel.h"
#include "object/fr_object_antenna.h"
#include "vehicle/fr_vehicle_car.h"

/////////////////////////////////////////////////////////////////////
//
// Stuff to read in the initial data for the cars
//
/////////////////////////////////////////////////////////////////////

#define READ_MAX_WORDLEN 256
#define READ_COMMENT_CHAR ';'

extern bool ReadWord(char* buf, FILE* fp);
static bool ReadFileName(char* name, FILE* fp);
static bool ReadInt(int* n, FILE* fp);
static bool ReadBool(bool* b, FILE* fp);
extern bool ReadReal(REAL* real, FILE* fp);
extern bool ReadVec(FrVector3* vec, FILE* fp);
static bool ReadMat(FrMatrix3* mat, FILE* fp);
static int ReadNumberList(int* numList, int maxNum, FILE* fp);

static bool Compare(char* word, char* token);

static void SetCarDefaults(FrCar* car);
static bool ReadCarInfo(FILE* fp, const CHAR* szRoot);
static bool ReadWheelInfo(FILE* fp);
static bool ReadBodyInfo(FILE* fp);
static bool ReadAerialInfo(FILE* fp);
static bool ReadSpringInfo(FILE* fp);
static bool ReadAxleInfo(FILE* fp);
static bool ReadSpinnerInfo(FILE* fp);
static bool ReadPinInfo(FILE* fp);
static int UnknownWordMessage(char* word);
static void InvalidVariable(char* object);
static void ShowErrorMessage(char* word);
static void InvalidNumberList(char* object);

extern bool ReadAllCarInfo(char* fileName);
extern bool ReadAllCarInfoMultiple();
extern bool ReadAllCarPackagesMultiple();
extern bool ReadAllCarKeysMultiple();

extern bool WriteOneCarInfo(CAR_INFO* carInfo, FILE* fp);
extern bool WriteAllCarInfoMultiple(CAR_INFO* carInfo, int nCars);
extern bool WriteAllCarInfoSingle(CAR_INFO* carInfo, int nCars, char* filename);

#endif // FR_SYSTEM_CONFIGURATION_READER_H
