#include <filesystem>
#include "vehicle/fr_vehicle_options.h"
#include "vehicle/fr_vehicle_skins.h"
//-----------------------------------------------------------------------------
// File: fr_vehicle_parameter_reader.cpp
//
// Desc:
//
// Copyright (c) BirdSentinel
//-----------------------------------------------------------------------------
#include "system/fr_system_engine.h"
#include "system/fr_system_configuration_reader.h"
#include "math/fr_math_geometry.h"
#include "system/fr_system_globals.h"
#include "render/fr_render_textures.h"
#include "race/fr_race_championship.h"
#include "render/fr_render_pipeline.h"
#include "nav/fr_nav_car_driver.h"

#include "system/fr_system_settings.h"

bool ReadAIInfo(FILE* fp);
void InitCarInfo(CAR_INFO* allCarInfo, int nCars);

int* CarList;
int CarListSize = 0;

int WheelList[CAR_NWHEELS];
int WheelListSize = 0;

int SpringList[CAR_NWHEELS];
int SpringListSize = 0;

int AxleList[CAR_NWHEELS];
int AxleListSize = 0;

int PinList[CAR_NWHEELS];
int PinListSize = 0;

int ModelList[MAX_CAR_MODEL_TYPES];
int ModelListSize = 0;

static char ErrorMessage[READ_MAX_WORDLEN];

static const char* FrCarParameterFile = "car parameters";

// Optional fields from newer car formats must not abort catalogue discovery.
// Consume their value on this line, keeping the enclosing block delimiter.
static int FrUnknownCarField(FILE* fp, const char* word) {
    fprintf(stderr, "%s: unsupported optional field %s\n", FrCarParameterFile, word);
    int ch;
    int quote = 0;
    int depth = 0;
    while ((ch = fgetc(fp)) != EOF) {
        if (quote) {
            if (ch == quote)
                quote = 0;
        } else if (ch == '"' || ch == '\'')
            quote = ch;
        else if (ch == '{')
            ++depth;
        else if (ch == '}') {
            if (!depth) {
                ungetc(ch, fp);
                break;
            }
            if (--depth == 0)
                break;
        } else if (ch == '\n' && !depth)
            break;
    }
    return IDYES;
}

/////////////////////////////////////////////////////////////////////
//
// ReadWord: get the next word in buf, return FALSE if no more words
//
/////////////////////////////////////////////////////////////////////

bool ReadWord(char* buf, FILE* fp) {
    // Do not seek backwards through comments: text-mode ftell/fseek can
    // skip lines in downloaded parameter files using LF line endings.
    // Keep delimiters separate, and retain fgetc's int so EOF is unambiguous.
    int ch;
    for (;;) {
        do {
            ch = fgetc(fp);
        } while (ch != EOF && (isspace(ch) || ch == ','));
        if (ch != READ_COMMENT_CHAR)
            break;
        ch = fgetc(fp);
        // Allow any property after the escaped comment prefix.
        if (ch == ')')
            continue;
        while (ch != EOF && ch != '\n')
            ch = fgetc(fp);
    }
    buf[0] = '\0';
    if (ch == EOF)
        return FALSE;
    int length = 0;
    buf[length++] = char(ch);
    if (ch != '{' && ch != '}') {
        while ((ch = fgetc(fp)) != EOF) {
            if (isspace(ch) || ch == ',' || ch == '{' || ch == '}' || ch == READ_COMMENT_CHAR) {
                ungetc(ch, fp);
                break;
            }
            if (length >= READ_MAX_WORDLEN - 1) {
                ShowErrorMessage("Car parameter token is too long");
                return FALSE;
            }
            buf[length++] = char(ch);
        }
    }
    buf[length] = '\0';
    return TRUE;
}

/////////////////////////////////////////////////////////////////////
//
// ReadFileName:
//
/////////////////////////////////////////////////////////////////////

bool ReadFileName(char* name, FILE* fp) {
    // Read next word
    if (!ReadWord(name, fp)) {
        ShowErrorMessage("Could not find file name");
        return FALSE;
    }

    const char delimiter = name[0];
    if (delimiter == '\'' || delimiter == '\"') {
        size_t length = strlen(name);
        if (length > 1 && name[length - 1] == delimiter)
            --length;
        else {
            // Some distributed cars omit the closing quote on NONE. Never
            // absorb the following MODEL declaration into this filename.
            int ch;
            while ((ch = fgetc(fp)) != EOF && ch != '\n' && ch != '\r' && ch != delimiter) {
                if (length >= READ_MAX_WORDLEN - 1) {
                    name[0] = '\0';
                    ShowErrorMessage("Car parameter filename is too long");
                    return FALSE;
                }
                name[length++] = char(ch);
            }
        }
        while (length > 1 && isspace(static_cast<unsigned char>(name[length - 1])))
            --length;
        memmove(name, name + 1, length - 1);
        name[length - 1] = '\0';
    }

    // Check for NULL keywords
    if (Compare(name, "NULL") || Compare(name, "NONE") || Compare(name, "0")) {
        name[0] = '\0';
    }

    return TRUE;
}

/////////////////////////////////////////////////////////////////////
//
// ReadInt:
//
/////////////////////////////////////////////////////////////////////

bool ReadInt(int* n, FILE* fp) {
    if (fscanf(fp, "%d", n) != 1) {
        ShowErrorMessage("Could not read integer");
        return FALSE;
    } else {
        return TRUE;
    }
}

/////////////////////////////////////////////////////////////////////
//
// ReadBool:
//
/////////////////////////////////////////////////////////////////////

bool ReadBool(bool* b, FILE* fp) {
    char word[READ_MAX_WORDLEN];

    *b = FALSE;

    if (!ReadWord(word, fp)) {
        return FALSE;
    }

    if (Compare(word, "TRUE") || Compare(word, "1") || Compare(word, "YES")) {
        *b = TRUE;
    } else if (Compare(word, "FALSE") || Compare(word, "0") || Compare(word, "NO")) {
        *b = FALSE;
    } else {
        return FALSE;
    }

    return TRUE;
}

/////////////////////////////////////////////////////////////////////
//
// ReadReal:
//
/////////////////////////////////////////////////////////////////////

bool ReadReal(REAL* r, FILE* fp) {
    /*char ch;
    // Skip white space and commas
    while (isspace(ch = fgetc(fp)) || (ch == ',')) {
    };

    if (fscanf(fp, "%f", r) == EOF) {
        return FALSE;
    } else {
        return TRUE;
    }*/
    char word[READ_MAX_WORDLEN];

    if (!ReadWord(word, fp)) {
        return FALSE;
    } else {
        char* end = NULL;
        const double value = strtod(word, &end);
        // Accept numeric prefixes through atof (Bruiser
        // ships 42.5.000000) and maps non-numeric tokens to zero.
        // Non-finite values must not enter the physics engine.
        *r = 0;
        if (!_finite(value) || !_finite((REAL)value)) {
            fprintf(stderr, "%s: invalid numeric value %s\n", FrCarParameterFile, word);
            return FALSE;
        }
        *r = (REAL)value;
        return TRUE;
    }
}

/////////////////////////////////////////////////////////////////////
//
// ReadVec:
//
/////////////////////////////////////////////////////////////////////

bool ReadVec(FrVector3* vec, FILE* fp) {
    int iR;

    for (iR = 0; iR < 3; iR++) {
        if (!ReadReal(&vec->v[iR], fp)) {
            ShowErrorMessage("Could not read vector");
            return FALSE;
        }
    }
    return TRUE;
}

/////////////////////////////////////////////////////////////////////
//
// ReadMat:
//
/////////////////////////////////////////////////////////////////////

bool ReadMat(FrMatrix3* mat, FILE* fp) {
    int iV;

    for (iV = 0; iV < 3; iV++) {
        if (!ReadVec(&mat->mv[iV], fp)) {
            ShowErrorMessage("Could not read Matrix");
            return FALSE;
        }
    }
    return TRUE;
}

/////////////////////////////////////////////////////////////////////
//
// ToUpper: Convert a string to upper case
//
/////////////////////////////////////////////////////////////////////

bool StringToUpper(char* string) {
    int iChar;
    int sLen = strlen(string);

    if (sLen > READ_MAX_WORDLEN)
        return FALSE;

    for (iChar = 0; iChar < sLen; ++iChar) {
        string[iChar] = (char)toupper(string[iChar]);
    }
    return TRUE;
}

/////////////////////////////////////////////////////////////////////
//
// Compare: compare two strings without checking case
//
/////////////////////////////////////////////////////////////////////

/*bool Compare(char *word, char *token)
{
    // Convert strings to upper case
    if (!StringToUpper(word) || !StringToUpper(token)) {
        return FALSE;
    }

    // Compare them
    if (strcmp(word, token) != 0) {
        return FALSE;
    }

    return TRUE;
}*/

bool Compare(char* word, char* token) {
    unsigned int wordLen;
    unsigned int iChar;

    wordLen = strlen(word);

    if (wordLen != strlen(token))
        return FALSE;

    for (iChar = 0; iChar < wordLen; iChar++) {
        if (toupper(word[iChar]) != toupper(token[iChar])) {
            return FALSE;
        }
    }

    return TRUE;
}

/////////////////////////////////////////////////////////////////////
//
// ReadNumberList: Translate a comma, hyphen number list
//
/////////////////////////////////////////////////////////////////////

int ReadNumberList(int* numList, int maxNum, FILE* fp) {
    int iN = 0;
    int startNum, endNum, tmpNum;
    bool doneList;
    char ch;

    // Skip white space
    while (isspace(ch = fgetc(fp))) {
        NULL;
    }
    ungetc(ch, fp);

    // Read the first number
    if ((!ReadInt(&numList[iN++], fp))) {
        return 0;
    }

    if (numList[0] < 0) {
        return -1;
    }

    // Read in the rest of the numbers
    doneList = FALSE;
    while (!doneList) {

        // Make sure there is no overflow
        if (iN > maxNum) {
            return -1;
        }

        // skip white space
        while (isspace(ch = fgetc(fp))) {
            NULL;
        }

        // parse the list
        switch (ch) {

            // comma separated list
            case ',':
                if (!ReadInt(&numList[iN++], fp)) {
                    return iN - 1;
                }
                break;

            // dash separated list
            case '-':
                if (!ReadInt(&endNum, fp)) {
                    return -1;
                } else {
                    if (endNum < 0 || endNum >= maxNum)
                        return -1;
                    startNum = numList[--iN];
                    if (endNum < startNum) {
                        tmpNum = startNum;
                        startNum = endNum;
                        endNum = tmpNum;
                    }
                    while (startNum <= endNum) {
                        numList[iN++] = startNum++;
                    }
                }
                break;

            // end of list
            default:
                ungetc(ch, fp);
                doneList = TRUE;
                break;
        }
    }
    return iN;
}

/////////////////////////////////////////////////////////////////////
//
// ReadAllCarInfo:
//
/////////////////////////////////////////////////////////////////////
//$MD: removed

/////////////////////////////////////////////////////////////////////
//
// ReadCarInfo:
//
/////////////////////////////////////////////////////////////////////

static void FrStoreCarFilename(char* destination, const char* root, const char* name,
                               size_t capacity = MAX_CAR_FILENAME) {
    const bool relative = name[0] && name[1] != ':';
    _snprintf(destination, capacity, "%s%s%s", relative ? root : "", relative ? "\\" : "", name);
    destination[capacity - 1] = '\0';
}

bool ReadCarInfo(FILE* fp, const CHAR* szRoot) {
    char ch;
    char word[READ_MAX_WORDLEN];
    int iCar, iModel;
    bool tBool;
    // char *fileName;

    REAL tReal;
    int tInt, tInt2, tInt3;
    FrVector3 tVec;

    // Use the same lexer for block openings, including comments and whitespace.
    if (!ReadWord(word, fp) || !Compare(word, "{"))
        return FALSE;

    // Read in keywords and act on them
    while (ReadWord(word, fp) && !Compare(word, "}")) {

        // MODEL FILE
        if (Compare(word, "MODEL")) {
            if ((ModelListSize = ReadNumberList(ModelList, MAX_CAR_MODEL_TYPES, fp)) < 0) {
                InvalidNumberList("Model");
                return FALSE;
            }
            ReadFileName(word, fp);
            for (iCar = 0; iCar < CarListSize; iCar++) {
                for (iModel = 0; iModel < ModelListSize; iModel++) {
                    if (ModelList[iModel] >= MAX_CAR_MODEL_TYPES) {
                        return FALSE;
                    }
                    // - insert szRoot at the start, if the filename is relative non-null
                    //                    strncpy(CarInfo[CarList[iCar]].ModelFile[ModelList[iModel]], word,
                    //                    MAX_CAR_FILENAME);
                    FrStoreCarFilename(CarInfo[CarList[iCar]].ModelFile[ModelList[iModel]], szRoot, word);
                    //$PERF(cprince): no reason to do this check/fixup in shipping game.
                    //$END_MODIFICATIONS
                }
            }
        }

        // TPage file
        else if (Compare(word, "TPAGE")) {
            ReadFileName(word, fp);
            for (iCar = 0; iCar < CarListSize; iCar++) {
                /// - insert szRoot at the start, if the filename is relative non-null
                //                    strncpy(CarInfo[CarList[iCar]].ModelFile[ModelList[iModel]], word,
                //                    MAX_CAR_FILENAME);
                FrStoreCarFilename(CarInfo[CarList[iCar]].TPageFile, szRoot, word);
                //$PERF(cprince): no reason to do this check/fixup in shipping game.
                //$END_MODIFICATIONS
            }
        }

        // Carbox texture file
        else if (Compare(word, "TCARBOX")) {
            ReadFileName(word, fp);
            for (iCar = 0; iCar < CarListSize; iCar++) {
                /// - insert szRoot at the start, if the filename is relative non-null
                //                    strncpy(CarInfo[CarList[iCar]].ModelFile[ModelList[iModel]], word,
                //                    MAX_CAR_FILENAME);
                FrStoreCarFilename(CarInfo[CarList[iCar]].TCarBoxFile, szRoot, word);
                //$PERF(cprince): no reason to do this check/fixup in shipping game.
                //$END_MODIFICATIONS
            }
        }

        else if (Compare(word, "TSHADOW")) {
            ReadFileName(word, fp);
            char file[MAX_CAR_FILENAME];
            FrStoreCarFilename(file, szRoot, word);
            for (iCar = 0; iCar < CarListSize; ++iCar)
                FrSetCarShadow(CarList[iCar], file, NULL, -2);
        } else if (Compare(word, "SHADOWTABLE")) {
            REAL bounds[5] = {};
            for (int k = 0; k < 4; ++k)
                if (!ReadReal(&bounds[k], fp))
                    return FALSE;
            // Height is optional. Never eat the next declaration as a number.
            int next;
            do {
                next = fgetc(fp);
            } while (next == ' ' || next == '\t');
            if (next != EOF)
                ungetc(next, fp);
            if (next == '+' || next == '-' || next == '.' || (next >= '0' && next <= '9'))
                if (!ReadReal(&bounds[4], fp))
                    return FALSE;
            for (iCar = 0; iCar < CarListSize; ++iCar)
                FrSetCarShadow(CarList[iCar], NULL, bounds, -2);
        } else if (Compare(word, "SHADOWINDEX")) {
            ReadInt(&tInt, fp);
            for (iCar = 0; iCar < CarListSize; ++iCar)
                FrSetCarShadow(CarList[iCar], NULL, NULL, tInt);
        }

        // BOAT: the vehicle is a boat (floats, propeller drive, Boat Racing only)
        else if (Compare(word, "BOAT")) {
            if (!ReadBool(&tBool, fp))
                return FALSE;
            for (iCar = 0; iCar < CarListSize; ++iCar)
                FrCarOptionsFor(CarList[iCar]).boat = tBool;
        }

        else if (Compare(word, "CPUSELECTABLE") || Compare(word, "STATISTICS")) {
            const long cpu = Compare(word, "CPUSELECTABLE");
            if (!ReadBool(&tBool, fp))
                return FALSE;
            for (iCar = 0; iCar < CarListSize; ++iCar) {
                FrCarOptions& opt = FrCarOptionsFor(CarList[iCar]);
                (cpu ? opt.cpuSelectable : opt.statistics) = tBool;
            }
        } else if (Compare(word, "SFXENGINE") || Compare(word, "SFXSERVO") || Compare(word, "SFXHONK")) {
            const int kind = Compare(word, "SFXENGINE") ? 0 : Compare(word, "SFXSERVO") ? 1 : 2;
            if (!ReadFileName(word, fp))
                return FALSE;
            for (iCar = 0; iCar < CarListSize; ++iCar) {
                FrCarOptions& opt = FrCarOptionsFor(CarList[iCar]);
                FrStoreCarFilename(kind == 0   ? opt.engine
                                   : kind == 1 ? opt.servo
                                               : opt.honk,
                                   szRoot, word, sizeof(opt.engine));
            }
        } else if (Compare(word, "CAMATTACHED")) {
            if (!ReadWord(word, fp) || !Compare(word, "{")) {
                return FALSE;
            }
            for (iCar = 0; iCar < CarListSize; ++iCar) {
                auto& opt = FrCarOptionsFor(CarList[iCar]);
                opt.camera = 1;
                opt.useDefault = 0;
            }
            long closed = 0, valid = 1;
            while (ReadWord(word, fp)) {
                if (Compare(word, "}")) {
                    closed = 1;
                    break;
                }
                if (Compare(word, "HOODOFFSET") || Compare(word, "REAROFFSET")) {
                    const long hood = Compare(word, "HOODOFFSET");
                    if (!ReadVec(&tVec, fp)) {
                        valid = 0;
                        break;
                    }
                    for (iCar = 0; iCar < CarListSize; ++iCar) {
                        auto& opt = FrCarOptionsFor(CarList[iCar]);
                        for (int k = 0; k < 3; ++k)
                            (hood ? opt.hood : opt.rear)[k] = tVec.v[k];
                    }
                } else if (Compare(word, "HOODLOOK") || Compare(word, "REARLOOK")) {
                    const long hood = Compare(word, "HOODLOOK");
                    if (!ReadReal(&tReal, fp)) {
                        valid = 0;
                        break;
                    }
                    for (iCar = 0; iCar < CarListSize; ++iCar) {
                        auto& opt = FrCarOptionsFor(CarList[iCar]);
                        (hood ? opt.hoodLook : opt.rearLook) = tReal;
                    }
                } else if (Compare(word, "FIXEDOFFSET") || Compare(word, "FIXEDLOOK") ||
                           Compare(word, "USEDEFAULT")) {
                    const int kind = Compare(word, "FIXEDOFFSET") ? 0 : Compare(word, "FIXEDLOOK") ? 1 : 2;
                    if (!ReadBool(&tBool, fp)) {
                        valid = 0;
                        break;
                    }
                    for (iCar = 0; iCar < CarListSize; ++iCar) {
                        auto& opt = FrCarOptionsFor(CarList[iCar]);
                        (kind == 0 ? opt.fixedOffset : kind == 1 ? opt.fixedLook : opt.useDefault) = tBool;
                    }
                } else
                    FrUnknownCarField(fp, word);
            }
            if (!valid || !closed)
                return FALSE;
        }

        // ENV RGB
        else if (Compare(word, "ENVRGB")) {
            ReadInt(&tInt, fp);
            ReadInt(&tInt2, fp);
            ReadInt(&tInt3, fp);
            for (iCar = 0; iCar < CarListSize; iCar++) {
                CarInfo[CarList[iCar]].EnvRGB = (tInt << 16) | (tInt2 << 8) | tInt3;
            }
        }

        // COLLSKIN file
        else if (Compare(word, "COLL")) {
            ReadFileName(word, fp);
            for (iCar = 0; iCar < CarListSize; iCar++) {
                /// - insert szRoot at the start, if the filename is relative non-null
                //                    strncpy(CarInfo[CarList[iCar]].ModelFile[ModelList[iModel]], word,
                //                    MAX_CAR_FILENAME);
                FrStoreCarFilename(CarInfo[CarList[iCar]].CollFile, szRoot, word);
                //$PERF(cprince): no reason to do this check/fixup in shipping game.
                //$END_MODIFICATIONS
            }
        }

        // CoM position
        else if (Compare(word, "COM")) {
            ReadVec(&tVec, fp);
            // VecMulScalar(&tVec, OGU2GU_LENGTH)
            for (iCar = 0; iCar < CarListSize; iCar++) {
                CopyVec(&tVec, &CarInfo[CarList[iCar]].CoMOffset);
            }
        }

        // Weapon Offset
        else if (Compare(word, "WEAPON")) {
            ReadVec(&tVec, fp);
            // VecMulScalar(&tVec, OGU2GU_LENGTH)
            for (iCar = 0; iCar < CarListSize; iCar++) {
                CopyVec(&tVec, &CarInfo[CarList[iCar]].WeaponOffset);
            }
        }

        // BODY
        else if (Compare(word, "BODY")) {
            if (!ReadBodyInfo(fp))
                return FALSE;
        }

        // WHEEL
        else if (Compare(word, "WHEEL")) {
            if ((WheelListSize = ReadNumberList(WheelList, CAR_NWHEELS, fp)) < 1) {
                InvalidNumberList("Wheel");
                return FALSE;
            }
            if (!ReadWheelInfo(fp))
                return FALSE;
        }

        // AERIAL
        else if (Compare(word, "AERIAL")) {
            if (!ReadAerialInfo(fp))
                return FALSE;
        }

        // AI
        else if (Compare(word, "AI")) {
            if (!ReadAIInfo(fp))
                return FALSE;
        }

        // SPRING
        else if (Compare(word, "SPRING")) {
            if ((SpringListSize = ReadNumberList(SpringList, CAR_NWHEELS, fp)) < 1) {
                InvalidNumberList("Spring");
                return FALSE;
            }
            if (!ReadSpringInfo(fp))
                return FALSE;
        }

        // AXLE
        else if (Compare(word, "AXLE")) {
            if ((AxleListSize = ReadNumberList(AxleList, CAR_NWHEELS, fp)) < 1) {
                InvalidNumberList("Axle");
                return FALSE;
            }
            if (!ReadAxleInfo(fp))
                return FALSE;
        }

        // PIN
        else if (Compare(word, "PIN")) {
            if ((PinListSize = ReadNumberList(PinList, CAR_NWHEELS, fp)) < 1) {
                InvalidNumberList("Pin");
                return FALSE;
            }
            if (!ReadPinInfo(fp))
                return FALSE;
        }

        // SPINNER
        else if (Compare(word, "SPINNER")) {
            if (!ReadSpinnerInfo(fp))
                return FALSE;
        }

        // STEERRATE
        else if (Compare(word, "STEERRATE")) {
            ReadReal(&tReal, fp);
            // tReal *= OGU2GU_FREQ;
            for (iCar = 0; iCar < CarListSize; iCar++) {
                CarInfo[CarList[iCar]].SteerRate = tReal;
            }
        }

        // STEERMOD
        else if (Compare(word, "STEERMOD")) {
            ReadReal(&tReal, fp);
            for (iCar = 0; iCar < CarListSize; iCar++) {
                CarInfo[CarList[iCar]].SteerModifier = tReal;
            }
        }

        // ENGINERATE
        else if (Compare(word, "ENGINERATE")) {
            ReadReal(&tReal, fp);
            // tReal *= OGU2GU_FREQ;
            for (iCar = 0; iCar < CarListSize; iCar++) {
                CarInfo[CarList[iCar]].EngineRate = tReal;
            }
        }

        // TopSpeed
        else if (Compare(word, "TOPSPEED")) {
            ReadReal(&tReal, fp);
            tReal *= MPH2OGU_SPEED; // * OGU2GU_VEL;
            for (iCar = 0; iCar < CarListSize; iCar++) {
                CarInfo[CarList[iCar]].TopSpeed = tReal;
            }
        }

        // MaxRevs
        else if (Compare(word, "MAXREVS")) {
            ReadReal(&tReal, fp);
            tReal *= MPH2OGU_SPEED; // * OGU2GU_VEL;
            for (iCar = 0; iCar < CarListSize; iCar++) {
                CarInfo[CarList[iCar]].MaxRevs = tReal;
            }
        }

        // DownForcMod
        else if (Compare(word, "DOWNFORCEMOD")) {
            ReadReal(&tReal, fp);
            for (iCar = 0; iCar < CarListSize; iCar++) {
                CarInfo[CarList[iCar]].DownForceMod = tReal;
            }
        }

        // NAME
        else if (Compare(word, "NAME")) {
            ReadFileName(word, fp);
            for (iCar = 0; iCar < CarListSize; iCar++) {
                strncpy(CarInfo[CarList[iCar]].Name, word, CAR_NAMELEN - 1);
            }
        }

        // ALLOWED BEST TIME
        else if (Compare(word, "BESTTIME")) {
            ReadBool(&tBool, fp);
            for (iCar = 0; iCar < CarListSize; iCar++) {
                CarInfo[CarList[iCar]].AllowedBestTime = tBool;
            }
        }

        // SELECTABLE
        else if (Compare(word, "SELECTABLE")) {
            ReadBool(&tBool, fp);
            for (iCar = 0; iCar < CarListSize; iCar++) {
                CarInfo[CarList[iCar]].Selectable = tBool; // $MD: actually use selectable bit
            }
        }

        // OBTAIN
        else if (Compare(word, "OBTAIN")) {
            ReadInt(&tInt, fp);
            for (iCar = 0; iCar < CarListSize; iCar++) {
                CarInfo[CarList[iCar]].ObtainMethod = (CAR_OBTAIN)tInt;
            }
        }

        // CLASS
        else if (Compare(word, "CLASS")) {
            ReadInt(&tInt, fp);
            for (iCar = 0; iCar < CarListSize; iCar++) {
                CarInfo[CarList[iCar]].Class = (CAR_CLASS)tInt;
            }
        }

        // RATING
        else if (Compare(word, "RATING")) {
            ReadInt(&tInt, fp);
            for (iCar = 0; iCar < CarListSize; iCar++) {
                CarInfo[CarList[iCar]].Rating = (CAR_RATING)tInt;
            }
        }

        // TopEnd
        else if (Compare(word, "TOPEND")) {
            ReadReal(&tReal, fp);
            for (iCar = 0; iCar < CarListSize; iCar++) {
                CarInfo[CarList[iCar]].TopEnd = tReal;
            }
        }

        // Acc
        else if (Compare(word, "ACC")) {
            ReadReal(&tReal, fp);
            for (iCar = 0; iCar < CarListSize; iCar++) {
                CarInfo[CarList[iCar]].Acc = tReal;
            }
        }

        // Weight
        else if (Compare(word, "WEIGHT")) {
            ReadReal(&tReal, fp);
            for (iCar = 0; iCar < CarListSize; iCar++) {
                CarInfo[CarList[iCar]].Weight = tReal;
            }
        }

        // Handling
        else if (Compare(word, "Handling")) {
            ReadReal(&tReal, fp);
            for (iCar = 0; iCar < CarListSize; iCar++) {
                CarInfo[CarList[iCar]].Handling = tReal;
            }
        }

        // Transmission
        else if (Compare(word, "TRANS")) {
            ReadInt(&tInt, fp);
            for (iCar = 0; iCar < CarListSize; iCar++) {
                CarInfo[CarList[iCar]].Trans = tInt;
            }
        }

        // DEFAULT
        else {
            if (FrUnknownCarField(fp, word) == IDNO) {
                fclose(fp);
                return FALSE;
            }
        }
    }

    return TRUE;
}

/////////////////////////////////////////////////////////////////////
//
// ReadBodyInfo:
//
/////////////////////////////////////////////////////////////////////

bool ReadBodyInfo(FILE* fp) {
    char ch;
    char word[READ_MAX_WORDLEN];
    int iCar;

    int tInt;
    REAL tReal;
    FrVector3 tVec;
    FrMatrix3 tMat;

    // Use the same lexer for block openings, including comments and whitespace.
    if (!ReadWord(word, fp) || !Compare(word, "{"))
        return FALSE;

    // Read in keywords and act on them
    while (ReadWord(word, fp) && !Compare(word, "}")) {

        // MODEL NUMBER
        if (Compare(word, "MODELNUM")) {
            ReadInt(&tInt, fp);
            for (iCar = 0; iCar < CarListSize; iCar++) {
                CarInfo[CarList[iCar]].Body.ModelNum = tInt;
            }
        }

        // OFFSET
        else if (Compare(word, "OFFSET")) {
            ReadVec(&tVec, fp);
            // VecMulScalar(&tVec, OGU2GU_LENGTH);
            for (iCar = 0; iCar < CarListSize; iCar++) {
                CopyVec(&tVec, &CarInfo[CarList[iCar]].Body.Offset);
            }
        }

        // MASS
        else if (Compare(word, "MASS")) {
            ReadReal(&tReal, fp);
            // tReal *= OGU2GU_MASS;
            for (iCar = 0; iCar < CarListSize; iCar++) {
                CarInfo[CarList[iCar]].Body.Mass = tReal;
            }
        }

        // INERTIA
        else if (Compare(word, "INERTIA")) {
            ReadMat(&tMat, fp);
            // tReal *= OGU2GU_INERTIA;
            for (iCar = 0; iCar < CarListSize; iCar++) {
                CopyMat(&tMat, &CarInfo[CarList[iCar]].Body.Inertia);
            }
        }

        // GRAVITY
        else if (Compare(word, "GRAVITY")) {
            ReadReal(&tReal, fp);
            // tReal *= OGU2GU_ACC;
            for (iCar = 0; iCar < CarListSize; iCar++) {
                CarInfo[CarList[iCar]].Body.Gravity = tReal;
            }
        }

        // HARDNESS
        else if (Compare(word, "HARDNESS")) {
            ReadReal(&tReal, fp);
            for (iCar = 0; iCar < CarListSize; iCar++) {
                CarInfo[CarList[iCar]].Body.Hardness = tReal;
            }
        }

        // RESISTANCE
        else if (Compare(word, "RESISTANCE")) {
            ReadReal(&tReal, fp);
            for (iCar = 0; iCar < CarListSize; iCar++) {
                CarInfo[CarList[iCar]].Body.Resistance = tReal;
            }
        }

        // RESISTANCE
        else if (Compare(word, "ANGRES")) {
            ReadReal(&tReal, fp);
            for (iCar = 0; iCar < CarListSize; iCar++) {
                CarInfo[CarList[iCar]].Body.AngResistance = tReal;
            }
        }

        // RESMOD
        else if (Compare(word, "RESMOD")) {
            ReadReal(&tReal, fp);
            for (iCar = 0; iCar < CarListSize; iCar++) {
                CarInfo[CarList[iCar]].Body.ResModifier = tReal;
            }
        }

        // STATICFRICTION
        else if (Compare(word, "STATICFRICTION")) {
            ReadReal(&tReal, fp);
            for (iCar = 0; iCar < CarListSize; iCar++) {
                CarInfo[CarList[iCar]].Body.StaticFriction = tReal;
            }
        }

        // KINETICFRICTION
        else if (Compare(word, "KINETICFRICTION")) {
            ReadReal(&tReal, fp);
            for (iCar = 0; iCar < CarListSize; iCar++) {
                CarInfo[CarList[iCar]].Body.KineticFriction = tReal;
            }
        }

        // GRIP
        else if (Compare(word, "GRIP")) {
            ReadReal(&tReal, fp);
            for (iCar = 0; iCar < CarListSize; iCar++) {
                CarInfo[CarList[iCar]].Body.Grip = tReal;
            }
        }

        // Default
        else {
            if (FrUnknownCarField(fp, word) == IDNO) {
                fclose(fp);
                return FALSE;
            }
        }
    }

    return TRUE;
}

/////////////////////////////////////////////////////////////////////
//
// ReadWheelInfo:
//
/////////////////////////////////////////////////////////////////////

bool ReadWheelInfo(FILE* fp) {
    char ch;
    char word[READ_MAX_WORDLEN];
    int iCar, iWheel;

    int tInt;
    bool tBool;
    REAL tReal;
    FrVector3 tVec;

    // Use the same lexer for block openings, including comments and whitespace.
    if (!ReadWord(word, fp) || !Compare(word, "{"))
        return FALSE;

    // Read in keywords and act on them
    while (ReadWord(word, fp) && !Compare(word, "}")) {

        // MODEL NUMBER
        if (Compare(word, "MODELNUM")) {
            ReadInt(&tInt, fp);
            for (iCar = 0; iCar < CarListSize; iCar++) {
                for (iWheel = 0; iWheel < WheelListSize; iWheel++) {
                    CarInfo[CarList[iCar]].Wheel[WheelList[iWheel]].ModelNum = tInt;
                    /*if (tInt == CAR_MODEL_NONE) {
                        CarInfo[CarList[iCar]].Wheel[WheelList[iWheel]].IsPresent = FALSE;
                    } else {
                        CarInfo[CarList[iCar]].Wheel[WheelList[iWheel]].IsPresent = TRUE;
                    }*/
                }
            }
        }

        // OFFSETS
        else if (Compare(word, "OFFSET1")) {
            ReadVec(&tVec, fp);
            // VecMulScalar(&tVec, OGU2GU_LENGTH);
            for (iCar = 0; iCar < CarListSize; iCar++) {
                for (iWheel = 0; iWheel < WheelListSize; iWheel++) {
                    CopyVec(&tVec, &CarInfo[CarList[iCar]].Wheel[WheelList[iWheel]].Offset1);
                }
            }
        } else if (Compare(word, "OFFSET2")) {
            ReadVec(&tVec, fp);
            // VecMulScalar(&tVec, OGU2GU_LENGTH);
            for (iCar = 0; iCar < CarListSize; iCar++) {
                for (iWheel = 0; iWheel < WheelListSize; iWheel++) {
                    CopyVec(&tVec, &CarInfo[CarList[iCar]].Wheel[WheelList[iWheel]].Offset2);
                }
            }
        }

        // RADIUS
        else if (Compare(word, "RADIUS")) {
            ReadReal(&tReal, fp);
            // tReal *= OGU2GU_LENGTH;
            for (iCar = 0; iCar < CarListSize; iCar++) {
                for (iWheel = 0; iWheel < WheelListSize; iWheel++) {
                    CarInfo[CarList[iCar]].Wheel[WheelList[iWheel]].Radius = tReal;
                }
            }
        }

        // MASS
        else if (Compare(word, "MASS")) {
            ReadReal(&tReal, fp);
            // tReal *= OGU2GU_MASS;
            for (iCar = 0; iCar < CarListSize; iCar++) {
                for (iWheel = 0; iWheel < WheelListSize; iWheel++) {
                    CarInfo[CarList[iCar]].Wheel[WheelList[iWheel]].Mass = tReal;
                }
            }
        }

        // GRAVITY
        else if (Compare(word, "GRAVITY")) {
            ReadReal(&tReal, fp);
            // tReal *= OGU2GU_ACC;
            for (iCar = 0; iCar < CarListSize; iCar++) {
                for (iWheel = 0; iWheel < WheelListSize; iWheel++) {
                    CarInfo[CarList[iCar]].Wheel[WheelList[iWheel]].Gravity = tReal;
                }
            }
        }

        // MAXPOS
        else if (Compare(word, "MAXPOS")) {
            ReadReal(&tReal, fp);
            // tReal *= OGU2GU_LENGTH;
            for (iCar = 0; iCar < CarListSize; iCar++) {
                for (iWheel = 0; iWheel < WheelListSize; iWheel++) {
                    CarInfo[CarList[iCar]].Wheel[WheelList[iWheel]].MaxPos = tReal;
                }
            }
        }

        // Grip
        else if (Compare(word, "GRIP")) {
            ReadReal(&tReal, fp);
            // tReal *= OGU2GU_GRIP;
            for (iCar = 0; iCar < CarListSize; iCar++) {
                for (iWheel = 0; iWheel < WheelListSize; iWheel++) {
                    CarInfo[CarList[iCar]].Wheel[WheelList[iWheel]].Grip = tReal;
                }
            }
        }

        // STATIC FRICTION
        else if (Compare(word, "STATICFRICTION")) {
            ReadReal(&tReal, fp);
            for (iCar = 0; iCar < CarListSize; iCar++) {
                for (iWheel = 0; iWheel < WheelListSize; iWheel++) {
                    CarInfo[CarList[iCar]].Wheel[WheelList[iWheel]].StaticFriction = tReal;
                }
            }
        }

        // KINETIC FRICTION
        else if (Compare(word, "KINETICFRICTION")) {
            ReadReal(&tReal, fp);
            for (iCar = 0; iCar < CarListSize; iCar++) {
                for (iWheel = 0; iWheel < WheelListSize; iWheel++) {
                    CarInfo[CarList[iCar]].Wheel[WheelList[iWheel]].KineticFriction = tReal;
                }
            }
        }

        // AXLE FRICTION
        else if (Compare(word, "AXLEFRICTION")) {
            ReadReal(&tReal, fp);
            for (iCar = 0; iCar < CarListSize; iCar++) {
                for (iWheel = 0; iWheel < WheelListSize; iWheel++) {
                    CarInfo[CarList[iCar]].Wheel[WheelList[iWheel]].AxleFriction = tReal;
                }
            }
        }

        // STEER RATIO
        else if (Compare(word, "STEERRATIO")) {
            ReadReal(&tReal, fp);
            // tReal *= OGU2GU_FORCE;
            for (iCar = 0; iCar < CarListSize; iCar++) {
                for (iWheel = 0; iWheel < WheelListSize; iWheel++) {
                    CarInfo[CarList[iCar]].Wheel[WheelList[iWheel]].SteerRatio = tReal;
                }
            }
        }

        // ENGINE RATIO
        else if (Compare(word, "ENGINERATIO")) {
            ReadReal(&tReal, fp);
            // tReal *= OGU2GU_FORCE;
            for (iCar = 0; iCar < CarListSize; iCar++) {
                for (iWheel = 0; iWheel < WheelListSize; iWheel++) {
                    CarInfo[CarList[iCar]].Wheel[WheelList[iWheel]].EngineRatio = tReal;
                }
            }
        }

        // WHEEL STATUS
        else if (Compare(word, "ISTURNABLE")) {
            ReadBool(&tBool, fp);
            for (iCar = 0; iCar < CarListSize; iCar++) {
                for (iWheel = 0; iWheel < WheelListSize; iWheel++) {
                    CarInfo[CarList[iCar]].Wheel[WheelList[iWheel]].IsTurnable = tBool;
                }
            }
        } else if (Compare(word, "ISPOWERED")) {
            ReadBool(&tBool, fp);
            for (iCar = 0; iCar < CarListSize; iCar++) {
                for (iWheel = 0; iWheel < WheelListSize; iWheel++) {
                    CarInfo[CarList[iCar]].Wheel[WheelList[iWheel]].IsPowered = tBool;
                }
            }
        } else if (Compare(word, "ISPRESENT")) {
            ReadBool(&tBool, fp);
            for (iCar = 0; iCar < CarListSize; iCar++) {
                for (iWheel = 0; iWheel < WheelListSize; iWheel++) {
                    CarInfo[CarList[iCar]].Wheel[WheelList[iWheel]].IsPresent = tBool;
                }
            }
        }

        // SKIDWIDTH
        else if (Compare(word, "SKIDWIDTH")) {
            ReadReal(&tReal, fp);
            // tReal *= OGU2GU_LENGTH;
            for (iCar = 0; iCar < CarListSize; iCar++) {
                for (iWheel = 0; iWheel < WheelListSize; iWheel++) {
                    CarInfo[CarList[iCar]].Wheel[WheelList[iWheel]].SkidWidth = tReal;
                }
            }
        }

        // TOEIN
        else if (Compare(word, "TOEIN")) {
            ReadReal(&tReal, fp);
            // tReal *= OGU2GU_LENGTH;
            for (iCar = 0; iCar < CarListSize; iCar++) {
                for (iWheel = 0; iWheel < WheelListSize; iWheel++) {
                    // CarInfo[CarList[iCar]].Wheel[WheelList[iWheel]].ToeIn = tReal;
                    CarInfo[CarList[iCar]].Wheel[WheelList[iWheel]].ToeIn = ZERO;
                }
            }
        }

        // Default
        else {
            if (FrUnknownCarField(fp, word) == IDNO) {
                fclose(fp);
                return FALSE;
            }
        }
    }

    return TRUE;
}

/////////////////////////////////////////////////////////////////////
//
// ReadSpringInfo:
//
/////////////////////////////////////////////////////////////////////

bool ReadSpringInfo(FILE* fp) {
    char ch;
    char word[READ_MAX_WORDLEN];
    int iCar, iSpring;

    int tInt;
    REAL tReal;
    FrVector3 tVec;

    // Use the same lexer for block openings, including comments and whitespace.
    if (!ReadWord(word, fp) || !Compare(word, "{"))
        return FALSE;

    // Read in keywords and act on them
    while (ReadWord(word, fp) && !Compare(word, "}")) {

        // MODEL NUMBER
        if (Compare(word, "MODELNUM")) {
            ReadInt(&tInt, fp);
            for (iCar = 0; iCar < CarListSize; iCar++) {
                for (iSpring = 0; iSpring < SpringListSize; iSpring++) {
                    CarInfo[CarList[iCar]].Spring[SpringList[iSpring]].ModelNum = tInt;
                }
            }
        }

        // OFFSETS
        else if (Compare(word, "OFFSET")) {
            ReadVec(&tVec, fp);
            // VecMulScalar(&tVec, OGU2GU_LENGTH);
            for (iCar = 0; iCar < CarListSize; iCar++) {
                for (iSpring = 0; iSpring < SpringListSize; iSpring++) {
                    CopyVec(&tVec, &CarInfo[CarList[iCar]].Spring[SpringList[iSpring]].Offset);
                }
            }
        }

        // LENGTH
        else if (Compare(word, "LENGTH")) {
            ReadReal(&tReal, fp);
            // tReal *= OGU2GU_LENGTH;
            for (iCar = 0; iCar < CarListSize; iCar++) {
                for (iSpring = 0; iSpring < SpringListSize; iSpring++) {
                    CarInfo[CarList[iCar]].Spring[SpringList[iSpring]].Length = tReal;
                }
            }
        }

        // Stiffness
        else if (Compare(word, "STIFFNESS")) {
            ReadReal(&tReal, fp);
            // tReal *= OGU2GU_STIFFNESS;
            for (iCar = 0; iCar < CarListSize; iCar++) {
                for (iSpring = 0; iSpring < SpringListSize; iSpring++) {
                    CarInfo[CarList[iCar]].Spring[SpringList[iSpring]].Stiffness = tReal;
                }
            }
        }

        // Damping
        else if (Compare(word, "DAMPING")) {
            ReadReal(&tReal, fp);
            // tReal *= OGU2GU_DAMPING;
            for (iCar = 0; iCar < CarListSize; iCar++) {
                for (iSpring = 0; iSpring < SpringListSize; iSpring++) {
                    CarInfo[CarList[iCar]].Spring[SpringList[iSpring]].Damping = tReal;
                }
            }
        }

        // Restitution
        else if (Compare(word, "RESTITUTION")) {
            ReadReal(&tReal, fp);
            for (iCar = 0; iCar < CarListSize; iCar++) {
                for (iSpring = 0; iSpring < SpringListSize; iSpring++) {
                    CarInfo[CarList[iCar]].Spring[SpringList[iSpring]].Restitution = tReal;
                }
            }
        }

        // Default
        else {
            if (FrUnknownCarField(fp, word) == IDNO) {
                fclose(fp);
                return FALSE;
            }
        }
    }

    return TRUE;
}

/////////////////////////////////////////////////////////////////////
//
// ReadAxleInfo:
//
/////////////////////////////////////////////////////////////////////

bool ReadAxleInfo(FILE* fp) {
    char ch;
    char word[READ_MAX_WORDLEN];
    int iCar, iAxle;

    int tInt;
    REAL tReal;
    FrVector3 tVec;

    // Use the same lexer for block openings, including comments and whitespace.
    if (!ReadWord(word, fp) || !Compare(word, "{"))
        return FALSE;

    // Read in keywords and act on them
    while (ReadWord(word, fp) && !Compare(word, "}")) {

        // MODEL NUMBER
        if (Compare(word, "MODELNUM")) {
            ReadInt(&tInt, fp);
            for (iCar = 0; iCar < CarListSize; iCar++) {
                for (iAxle = 0; iAxle < AxleListSize; iAxle++) {
                    CarInfo[CarList[iCar]].Axle[AxleList[iAxle]].ModelNum = tInt;
                }
            }
        }

        // OFFSET
        else if (Compare(word, "OFFSET")) {
            ReadVec(&tVec, fp);
            // VecMulScalar(&tVec, OGU2GU_LENGTH);
            for (iCar = 0; iCar < CarListSize; iCar++) {
                for (iAxle = 0; iAxle < AxleListSize; iAxle++) {
                    CopyVec(&tVec, &CarInfo[CarList[iCar]].Axle[AxleList[iAxle]].Offset);
                }
            }
        }

        // LENGTH
        else if (Compare(word, "LENGTH")) {
            ReadReal(&tReal, fp);
            // tReal *= OGU2GU_LENGTH;
            for (iCar = 0; iCar < CarListSize; iCar++) {
                for (iAxle = 0; iAxle < AxleListSize; iAxle++) {
                    CarInfo[CarList[iCar]].Axle[AxleList[iAxle]].Length = tReal;
                }
            }
        }

        // Default
        else {
            if (FrUnknownCarField(fp, word) == IDNO) {
                fclose(fp);
                return FALSE;
            }
        }
    }

    return TRUE;
}

/////////////////////////////////////////////////////////////////////
//
// ReadPinInfo:
//
/////////////////////////////////////////////////////////////////////

bool ReadPinInfo(FILE* fp) {
    char ch;
    char word[READ_MAX_WORDLEN];
    int iCar, iPin;

    int tInt;
    REAL tReal;
    FrVector3 tVec;

    // Use the same lexer for block openings, including comments and whitespace.
    if (!ReadWord(word, fp) || !Compare(word, "{"))
        return FALSE;

    // Read in keywords and act on them
    while (ReadWord(word, fp) && !Compare(word, "}")) {

        // MODEL NUMBER
        if (Compare(word, "MODELNUM")) {
            ReadInt(&tInt, fp);
            for (iCar = 0; iCar < CarListSize; iCar++) {
                for (iPin = 0; iPin < PinListSize; iPin++) {
                    CarInfo[CarList[iCar]].Pin[PinList[iPin]].ModelNum = tInt;
                }
            }
        }

        // OFFSET
        else if (Compare(word, "OFFSET")) {
            ReadVec(&tVec, fp);
            // VecMulScalar(&tVec, OGU2GU_LENGTH);
            for (iCar = 0; iCar < CarListSize; iCar++) {
                for (iPin = 0; iPin < PinListSize; iPin++) {
                    CopyVec(&tVec, &CarInfo[CarList[iCar]].Pin[PinList[iPin]].Offset);
                }
            }
        }

        // LENGTH
        else if (Compare(word, "LENGTH")) {
            ReadReal(&tReal, fp);
            // tReal *= OGU2GU_LENGTH;
            for (iCar = 0; iCar < CarListSize; iCar++) {
                for (iPin = 0; iPin < PinListSize; iPin++) {
                    CarInfo[CarList[iCar]].Pin[PinList[iPin]].Length = tReal;
                }
            }
        }

        // Default
        else {
            if (FrUnknownCarField(fp, word) == IDNO) {
                fclose(fp);
                return FALSE;
            }
        }
    }

    return TRUE;
}

/////////////////////////////////////////////////////////////////////
//
// ReadSpinnerInfo
//
/////////////////////////////////////////////////////////////////////

bool ReadSpinnerInfo(FILE* fp) {
    char ch;
    char word[READ_MAX_WORDLEN];
    int iCar;

    int tInt;
    REAL tReal;
    FrVector3 tVec;

    // Use the same lexer for block openings, including comments and whitespace.
    if (!ReadWord(word, fp) || !Compare(word, "{"))
        return FALSE;

    // Read in keywords and act on them
    while (ReadWord(word, fp) && !Compare(word, "}")) {

        // MODEL NUMBERS
        if (Compare(word, "MODELNUM")) {
            ReadInt(&tInt, fp);
            for (iCar = 0; iCar < CarListSize; iCar++) {
                CarInfo[CarList[iCar]].Spinner.ModelNum = tInt;
            }
        }

        // OFFSET
        else if (Compare(word, "OFFSET")) {
            ReadVec(&tVec, fp);
            for (iCar = 0; iCar < CarListSize; iCar++) {
                CopyVec(&tVec, &CarInfo[CarList[iCar]].Spinner.Offset);
            }
        }

        // Axis of spin
        else if (Compare(word, "AXIS")) {
            ReadVec(&tVec, fp);
            for (iCar = 0; iCar < CarListSize; iCar++) {
                CopyVec(&tVec, &CarInfo[CarList[iCar]].Spinner.Axis);
            }
        }

        // Spin angular velocity
        else if (Compare(word, "ANGVEL")) {
            ReadReal(&tReal, fp);
            for (iCar = 0; iCar < CarListSize; iCar++) {
                CarInfo[CarList[iCar]].Spinner.AngVel = tReal;
            }
        }

        else if (Compare(word, "TYPE")) {
            ReadInt(&tInt, fp);
            for (iCar = 0; iCar < CarListSize; ++iCar)
                CarInfo[CarList[iCar]].Spinner.Type = tInt;
        } else if (Compare(word, "TRANS")) {
            ReadVec(&tVec, fp);
            for (iCar = 0; iCar < CarListSize; ++iCar)
                CarInfo[CarList[iCar]].Spinner.Trans = tVec;
        } else if (Compare(word, "TRANSVEL")) {
            ReadReal(&tReal, fp);
            for (iCar = 0; iCar < CarListSize; ++iCar)
                CarInfo[CarList[iCar]].Spinner.TransVel = tReal;
        }
        // Default
        else {
            if (FrUnknownCarField(fp, word) == IDNO) {
                fclose(fp);
                return FALSE;
            }
        }
    }
    return TRUE;
}

/////////////////////////////////////////////////////////////////////
//
// ReadAerialInfo:
//
/////////////////////////////////////////////////////////////////////

bool ReadAerialInfo(FILE* fp) {
    char ch;
    char word[READ_MAX_WORDLEN];
    int iCar;

    int tInt;
    REAL tReal;
    FrVector3 tVec;

    // Use the same lexer for block openings, including comments and whitespace.
    if (!ReadWord(word, fp) || !Compare(word, "{"))
        return FALSE;

    // Read in keywords and act on them
    while (ReadWord(word, fp) && !Compare(word, "}")) {

        // MODEL NUMBERS
        if (Compare(word, "SECMODELNUM")) {
            ReadInt(&tInt, fp);
            for (iCar = 0; iCar < CarListSize; iCar++) {
                CarInfo[CarList[iCar]].Aerial.SecModelNum = tInt;
            }
        } else if (Compare(word, "TOPMODELNUM")) {
            ReadInt(&tInt, fp);
            for (iCar = 0; iCar < CarListSize; iCar++) {
                CarInfo[CarList[iCar]].Aerial.TopModelNum = tInt;
            }
        }

        // OFFSET
        else if (Compare(word, "OFFSET")) {
            ReadVec(&tVec, fp);
            // VecMulScalar(&tVec, OGU2GU_LENGTH);
            for (iCar = 0; iCar < CarListSize; iCar++) {
                CopyVec(&tVec, &CarInfo[CarList[iCar]].Aerial.Offset);
            }
        }

        // LENGTH
        else if (Compare(word, "LENGTH")) {
            ReadReal(&tReal, fp);
            // tReal *= OGU2GU_LENGTH;
            for (iCar = 0; iCar < CarListSize; iCar++) {
                CarInfo[CarList[iCar]].Aerial.SecLen = tReal;
            }
        }

        // DIRECTION
        else if (Compare(word, "DIRECTION")) {
            ReadVec(&tVec, fp);
            for (iCar = 0; iCar < CarListSize; iCar++) {
                CopyVec(&tVec, &CarInfo[CarList[iCar]].Aerial.Direction);
            }
        }

        // STIFFNESS
        else if (Compare(word, "STIFFNESS")) {
            ReadReal(&tReal, fp);
            // tReal *= OGU2GU_FORCE / OGU2GU_LENGTH;
            for (iCar = 0; iCar < CarListSize; iCar++) {
                CarInfo[CarList[iCar]].Aerial.Stiffness = tReal;
            }
        }

        // DAMPING
        else if (Compare(word, "DAMPING")) {
            ReadReal(&tReal, fp);
            // tReal *= OGU2GU_DAMPING;
            for (iCar = 0; iCar < CarListSize; iCar++) {
                CarInfo[CarList[iCar]].Aerial.Damping = tReal;
            }
        }

        // Default
        else {
            if (FrUnknownCarField(fp, word) == IDNO) {
                fclose(fp);
                return FALSE;
            }
        }
    }

    return TRUE;
}

/////////////////////////////////////////////////////////////////////
//
// ReadAIInfo:
//
/////////////////////////////////////////////////////////////////////

bool ReadAIInfo(FILE* fp) {
    char ch;
    char word[READ_MAX_WORDLEN];
    int iCar;

    int tInt;
    REAL tReal;

    // Use the same lexer for block openings, including comments and whitespace.
    if (!ReadWord(word, fp) || !Compare(word, "{"))
        return FALSE;

    // Read in keywords and act on them
    while (ReadWord(word, fp) && !Compare(word, "}")) {

        // UNDERSTEER THRESHOLD
        if (Compare(word, "UNDERTHRESH")) {
            ReadReal(&tReal, fp);
            for (iCar = 0; iCar < CarListSize; iCar++) {
                CarInfo[CarList[iCar]].AI.understeerThreshold = tReal;
            }
        }

        // UNDERSTEER RANGE
        else if (Compare(word, "UNDERRANGE")) {
            ReadReal(&tReal, fp);
            for (iCar = 0; iCar < CarListSize; iCar++) {
                CarInfo[CarList[iCar]].AI.understeerRange = tReal;
            }
        }

        // UNDERSTEER FRONT
        else if (Compare(word, "UNDERFRONT")) {
            ReadReal(&tReal, fp);
            for (iCar = 0; iCar < CarListSize; iCar++) {
                CarInfo[CarList[iCar]].AI.understeerFront = tReal;
            }
        }

        // UNDERSTEER REAR
        else if (Compare(word, "UNDERREAR")) {
            ReadReal(&tReal, fp);
            for (iCar = 0; iCar < CarListSize; iCar++) {
                CarInfo[CarList[iCar]].AI.understeerRear = tReal;
            }
        }

        // UNDERSTEER MAX
        else if (Compare(word, "UNDERMAX")) {
            ReadReal(&tReal, fp);
            for (iCar = 0; iCar < CarListSize; iCar++) {
                CarInfo[CarList[iCar]].AI.understeerMax = tReal;
            }
        }

        // OVERSTEER THRESHOLD
        else if (Compare(word, "OVERTHRESH")) {
            ReadReal(&tReal, fp);
            for (iCar = 0; iCar < CarListSize; iCar++) {
                CarInfo[CarList[iCar]].AI.oversteerThreshold = tReal;
            }
        }

        // OVERSTEER RANGE
        else if (Compare(word, "OVERRANGE")) {
            ReadReal(&tReal, fp);
            for (iCar = 0; iCar < CarListSize; iCar++) {
                CarInfo[CarList[iCar]].AI.oversteerRange = tReal;
            }
        }

        // OVERSTEER MAX
        else if (Compare(word, "OVERMAX")) {
            ReadReal(&tReal, fp);
            for (iCar = 0; iCar < CarListSize; iCar++) {
                CarInfo[CarList[iCar]].AI.oversteerMax = tReal;
            }
        }

        // OVERSTEER FRONT
        else if (Compare(word, "OVERACCTHRESH")) {
            ReadReal(&tReal, fp);
            for (iCar = 0; iCar < CarListSize; iCar++) {
                CarInfo[CarList[iCar]].AI.oversteerAccelThreshold = tReal;
            }
        }

        // OVERSTEER REAR
        else if (Compare(word, "OVERACCRANGE")) {
            ReadReal(&tReal, fp);
            for (iCar = 0; iCar < CarListSize; iCar++) {
                CarInfo[CarList[iCar]].AI.oversteerAccelRange = tReal;
            }
        }

        // PICKUP BIAS
        else if (Compare(word, "PICKUPBIAS")) {
            ReadInt(&tInt, fp);
            for (iCar = 0; iCar < CarListSize; iCar++) {
                CarInfo[CarList[iCar]].AI.pickupBias = tInt;
            }
        }

        // BLOCK BIAS
        else if (Compare(word, "BLOCKBIAS")) {
            ReadInt(&tInt, fp);
            for (iCar = 0; iCar < CarListSize; iCar++) {
                CarInfo[CarList[iCar]].AI.blockBias = tInt;
            }
        }

        // OVERTAKE BIAS
        else if (Compare(word, "OVERTAKEBIAS")) {
            ReadInt(&tInt, fp);
            for (iCar = 0; iCar < CarListSize; iCar++) {
                CarInfo[CarList[iCar]].AI.overtakeBias = tInt;
            }
        }

        // SUSPENSION
        else if (Compare(word, "SUSPENSION")) {
            ReadInt(&tInt, fp);
            for (iCar = 0; iCar < CarListSize; iCar++) {
                CarInfo[CarList[iCar]].AI.suspension = tInt;
            }
        }

        // AGGRESSION
        else if (Compare(word, "AGGRESSION")) {
            ReadInt(&tInt, fp);
            for (iCar = 0; iCar < CarListSize; iCar++) {
                CarInfo[CarList[iCar]].AI.aggression = tInt;
            }
        }

        // Default
        else {
            if (FrUnknownCarField(fp, word) == IDNO) {
                fclose(fp);
                return FALSE;
            }
        }
    }

    return TRUE;
}

/////////////////////////////////////////////////////////////////////
//
// UnknownWordMessage:
//
/////////////////////////////////////////////////////////////////////

int UnknownWordMessage(char* word) {
    sprintf(ErrorMessage, "\"%s\"\n\nContinue?", word);
    //
    //    return Box("Unrecognised word:", ErrorMessage, MB_YESNO | MB_DEFBUTTON1 | MB_ICONQUESTION);
    // if we reach this point, something bad has happened.
    /// So always return value indicating that we don't want to continue.
    DumpMessage("Unrecognised word:", ErrorMessage);
    return IDNO;
    // -- Will we ever want option of continuing after an unrecognized word is found?
    /// If not, then remove this function.
    //$END_MODIFICATIONS
}

void ShowErrorMessage(char* word) {
    sprintf(ErrorMessage, "%s", word);
    DumpMessage("Initialisation Error", ErrorMessage);
}

void InvalidVariable(char* object) {
    sprintf(ErrorMessage, "Invalid variable for%s", object);
    DumpMessage("Initialisation Error", ErrorMessage);
}

void InvalidNumberList(char* object) {
    sprintf(ErrorMessage, "Invalid number list for\n%s", object);
    DumpMessage("Initialisation Error", ErrorMessage);
}

////////////////////////////////////////////////////////////////
//
// Write Car Info
//
////////////////////////////////////////////////////////////////
#define CARINFO_COMMENT_BAR "===================="

void InitCarInfo(CAR_INFO* allCarInfo, int nCars) {
    int iCar;
    CAR_INFO* carInfo;

    for (iCar = 0; iCar < nCars; iCar++) {
        carInfo = &allCarInfo[iCar];
        FrCarOptionsFor(iCar) = FrCarOptions{};
        FrCarOptionsFor(iCar).statistics = iCar <= CARID_AMW;

        carInfo->ObtainMethod = CAR_OBTAIN_NEVER;
        carInfo->Rating = CAR_RATING_PRO;
        carInfo->Class = CAR_CLASS_OTHER;
        carInfo->Acc = 0;
        carInfo->Handling = 0;
        carInfo->TopEnd = 0;
        carInfo->Trans = 0;
        carInfo->Weight = 0;
        carInfo->Modified = FALSE;
        carInfo->Moved = FALSE;
        carInfo->Name[0] = '\0';
        carInfo->Selectable = FALSE;
        carInfo->Spinner.Type = 1;
        SetVec(&carInfo->Spinner.Trans, 0, 3, 6);
        carInfo->Spinner.TransVel = 0.001f;
    }
}
bool FrReadCarInfo(FILE* fp, const char* root, const char* filename) {
    FrCarParameterFile = filename;
    return ReadCarInfo(fp, root);
}

// Text-mode input is intentional: downloaded assets contain both LF and CRLF.
extern void FrTestAttachedCarCamera();
extern void FrTestCPUCarSelection();
void FrTestCarParameterReader() {
    FILE* numeric = tmpfile();
    if (!numeric) { DumpMessage("Reader test", "Cannot create numeric fixture"); return; }
    fputs("1.8f, 0.0f, -2.5F, 1e-3f, 2500, 42.5.000000, 1.8foo, f, nan, inf, 1e100", numeric);
    rewind(numeric);
    const REAL expected[] = {1.8f, 0.0f, -2.5f, 0.001f, 2500.0f, 42.5f, 1.8f, 0.0f};
    bool numericValid = true;
    REAL value = 0;
    for (int i = 0; i < 8; ++i)
        numericValid = ReadReal(&value, numeric) && value == expected[i] && numericValid;
    for (int i = 0; i < 3; ++i)
        numericValid = !ReadReal(&value, numeric) && numericValid;
    fclose(numeric);
    if (!numericValid) { DumpMessage("Reader test", "Numeric compatibility validation failed"); return; }

    CAR_INFO saved = CarInfo[0];
    const auto savedOptions = FrCarOptionsFor(0);
    int index = 0;
    CarList = &index;
    CarListSize = 1;
    const char* files[] = {"tests/fixtures/car-reader/lf.txt", "tests/fixtures/car-reader/crlf.txt"};
    for (int fixture = 0; fixture < 2; ++fixture) {
        InitCarInfo(CarInfo, 1);
        const auto fixturePath = std::filesystem::path(__FILE__).parent_path().parent_path().parent_path() / files[fixture];
        FILE* fp = fopen(fixturePath.string().c_str(), "r");
        if (!fp) {
            DumpMessage("Reader test", "Missing fixture");
            return;
        }
        const bool parsed = FrReadCarInfo(fp, "D:", files[fixture]);
        fclose(fp);
        bool valid = parsed && !strcmp(CarInfo[0].CollFile, "D:\\cars/badbis/hull.hul") &&
                     !strcmp(CarInfo[0].TPageFile, "D:\\cars/badbis/car.bmp") &&
                     CarInfo[0].Body.ModelNum == 3 && CarInfo[0].Body.Mass == 2.0f &&
                     CarInfo[0].Spinner.Type == 2 && CarInfo[0].Spinner.Trans.v[2] == -5 &&
                     CarInfo[0].Spinner.TransVel > 3 && CarInfo[0].Spinner.ModelNum == 8 &&
                     CarInfo[0].Aerial.SecModelNum == 17 && CarInfo[0].Aerial.TopModelNum == 18 &&
                     CarInfo[0].CoMOffset.v[2] == 7.0f &&
                     strstr(CarInfo[0].TCarBoxFile, "carbox.bmp") != NULL && !CarInfo[0].ModelFile[4][0] &&
                     !CarInfo[0].ModelFile[5][0] &&
                     !strcmp(CarInfo[0].ModelFile[6], "D:\\cars/example with spaces.prm");
        const auto& opt = FrCarOptionsFor(0);
        valid = valid && !opt.cpuSelectable && opt.statistics && opt.camera && !opt.useDefault &&
                !opt.fixedOffset && opt.fixedLook && opt.hood[1] == -50 && opt.rear[2] == 20 &&
                opt.hoodLook == .03f && opt.rearLook == -.02f && !opt.honk[0] &&
                strstr(opt.engine, "cars/test/motor.wav") && strstr(opt.servo, "cars/test/servo.wav") &&
                CarInfo[0].EnvRGB == 0x0a141e;
        for (int wheel = 0; wheel < 4; ++wheel)
            valid = valid && CarInfo[0].Wheel[wheel].ModelNum == wheel + 4;
        if (!valid) {
            DumpMessage("Reader test", "Car section values were lost or assigned to the wrong section");
            return;
        }
    }
    CarInfo[0] = saved;
    FrCarOptionsFor(0) = savedOptions;
    CarList = NULL;
    CarListSize = 0;
    FrCarParameterFile = "car parameters";
    FrTestAttachedCarCamera();
    FrTestCPUCarSelection();
    fprintf(stderr, "PASS car parameter reader: LF/CRLF, comments, adjacent braces, optional fields and all "
                    "four wheels\n");
}
