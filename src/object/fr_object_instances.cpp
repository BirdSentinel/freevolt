// should this file be renamed EditInstance.cpp?  (Same for instance.h vs EditInstance.h)
//-----------------------------------------------------------------------------
// File: fr_object_instances.cpp
//
// Desc:
//
// Copyright (c) BirdSentinel
//-----------------------------------------------------------------------------
#include "system/fr_system_engine.h"
#include "object/fr_object_instances.h"
#include "render/fr_render_frontend_scene.h"
#include "level/fr_level_loader.h"
#include "camera/fr_camera_camera.h"
#include "math/fr_math_geometry.h"
#include "system/fr_system_globals.h"
#include "render/fr_render_lighting.h"
#include "render/fr_render_visibility.h"
#include "render/fr_render_objects.h"
#include "physics/fr_physics_collision.h"

#include "ui/fr_ui_text.h"
#include "render/fr_render_pipeline.h"
#include "input/fr_input_device.h"
#include "render/fr_render_mirrors.h"
#include "system/fr_system_settings.h"

//----------------------
// N64 Statics globals
//----------------------

// globals

long InstanceNum;
INSTANCE* CurrentInstance;
INSTANCE Instances[MAX_INSTANCES];
long InstanceModelNum;
INSTANCE_MODELS* InstanceModels;

static char InstanceAxis = 0, InstanceAxisType = 0, InstanceRgbType = TRUE;
static unsigned char LastModel;

// misc edit text

static char* InstanceAxisNames[] = {
    "X Y", "X Z", "Z Y", "X", "Y", "Z",
};

static char* InstanceAxisTypeNames[] = {
    "Camera",
    "World",
};

////////////////////////////
// load / setup instances //
////////////////////////////
void LoadInstances(char* file) {
    long i, j;
    FILE* fp;
    FILE_INSTANCE fin;

    // open instance file

    fp = fopen(file, "rb");

    // Instance files are optional for worlds without separate decorations.
    if (!fp) {
        InstanceNum = 0;
        return;
    }

    // loop thru all instances

    long count = 0;
    if (fread(&count, sizeof(count), 1, fp) != 1 || count < 0 || count > MAX_INSTANCES) {
        fclose(fp);
        InstanceNum = 0;
        DumpMessage("ERROR", "Invalid instance count in track .fin file (maximum 1024)");
        return;
    }
    const long dataStart = ftell(fp);
    fseek(fp, 0, SEEK_END);
    const long bytes = ftell(fp) - dataStart;
    fseek(fp, dataStart, SEEK_SET);
    if (bytes < count * (long)sizeof(FILE_INSTANCE)) {
        fclose(fp);
        InstanceNum = 0;
        DumpMessage("ERROR", "Truncated track .fin file");
        return;
    }
    InstanceNum = count;
    memset(Instances, 0, sizeof(Instances));
    printf("Track instances: %ld / %d\n", InstanceNum, MAX_INSTANCES);

    for (i = 0; i < InstanceNum; i++) {

        // load one file instance

        fread(&fin, sizeof(fin), 1, fp);

        if (EditMode == EDIT_INSTANCES) {
            VecMulScalar(&fin.WorldPos, EditScale);
            VecPlusEqVec(&fin.WorldPos, &EditOffset);
        }

        // find it's model set

        fin.Name[MAX_INSTANCE_FILENAME - 1] = 0;
        for (j = 0; j < InstanceModelNum; j++) {
            if (!strcmp(fin.Name, InstanceModels[j].Name)) {
                Instances[i].Model = (char)j;
                break;
            }
        }

        // Keep missing decorations visible through the same placeholder as other models.
        if (j == InstanceModelNum) {
            // INSTANCE::Model stores an eight-bit index.
            if (InstanceModelNum >= 256) { i--; InstanceNum--; continue; }
            auto* expanded = (INSTANCE_MODELS*)realloc(InstanceModels,
                sizeof(INSTANCE_MODELS) * (InstanceModelNum + 1));
            if (!expanded) { i--; InstanceNum--; continue; }
            InstanceModels = expanded;
            auto& missing = InstanceModels[InstanceModelNum];
            memset(&missing, 0, sizeof(missing));
            memcpy(missing.Name, fin.Name, MAX_INSTANCE_FILENAME);
            missing.Count = LoadModel("models/error.mdl", missing.Models, 0, MAX_INSTANCE_LOD,
                LOADMODEL_OFFSET_TPAGE, CurrentLevelInfo.InstanceRGBper);
            Instances[i].Model = (unsigned char)InstanceModelNum++;
        }

        // setup misc from file

        if (!_stricmp(fin.Name, "flouro") || !_stricmp(fin.Name, "lflouro")) // changed stricmp to _stricmp
            Instances[i].FrigMirrors = TRUE;
        else
            Instances[i].FrigMirrors = FALSE;

        Instances[i].r = fin.r;
        Instances[i].g = fin.g;
        Instances[i].b = fin.b;
        Instances[i].Priority = fin.Priority;
        Instances[i].Flag = fin.Flag;
        Instances[i].EnvRGB = fin.EnvRGB;
        Instances[i].LodBias = fin.LodBias;
        Instances[i].WorldPos = fin.WorldPos;
        Instances[i].WorldMatrix = fin.WorldMatrix;

        // zero model rgb?

        if (!(Instances[i].Flag & INSTANCE_SET_MODEL_RGB)) {
            Instances[i].r = 0;
            Instances[i].g = 0;
            Instances[i].b = 0;
            Instances[i].Flag |= INSTANCE_SET_MODEL_RGB;
        }

        // set bounding boxes + rgb's

        SetInstanceBoundingBoxes(&Instances[i]);
        AllocOneInstanceRGB(&Instances[i]);

        // set mirror flags

        if ((Instances[i].MirrorFlag = GetMirrorPlane(&Instances[i].WorldPos)))
            Instances[i].MirrorHeight = MirrorHeight;
    }

    // close instance file

    fclose(fp);
}

////////////////////////
// save instance file //
////////////////////////

//////////////////////
// edit an instance //
//////////////////////

//----------------------------------------------------------------------
// load / setup instances (N64)
//----------------------------------------------------------------------

///////////////////////
// alloc an instance //
///////////////////////

//////////////////////
// free an instance //
//////////////////////

////////////////////////
// draw all instances //
////////////////////////

/////////////////////////////////
// display info on an instance //
/////////////////////////////////

//////////////////////////
// load instance models //
//////////////////////////

void LoadInstanceModels(void) {
    FrInvalidateStaticInstances();
    long i;
    WIN32_FIND_DATA data;
    HANDLE handle;
    FILE* fp;
    char buf[256];
    char names[MAX_INSTANCE_MODELS][16];

    // zero num / ptr

    InstanceModelNum = 0;
    InstanceModels = NULL;

    // get first prm

    //
    //    sprintf(buf, "levels\\%s\\*.prm", CurrentLevelInfo.Dir);
    sprintf(buf, "%s\\*.prm", CurrentLevelInfo.szDir);
    //$END_MODIFICATIONS
    handle = FindFirstFile(buf, &data);
    if (handle == INVALID_HANDLE_VALUE)
        return;

    // loop thru each prm

    while (TRUE) // umm, how about a do-while here, guys?
    {

        // add to list?

        if (!(data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && InstanceModelNum < MAX_INSTANCE_MODELS) {
            for (i = 0; i < (long)strlen(data.cFileName) - 4; i++) {
                //
                //                data.cFileName[i] = toupper(data.cFileName[i]);
                data.cFileName[i] = (char)toupper(data.cFileName[i]);
                //$END_MODIFICATIONS
            }
            data.cFileName[i] = 0;
            memcpy(names[InstanceModelNum], data.cFileName, 16);
            InstanceModelNum++;
        }

        // get next

        if (!FindNextFile(handle, &data))
            break;
    }

    // close search handle

    FindClose(handle);

    // alloc ram for instance models structure

    InstanceModels = (INSTANCE_MODELS*)malloc(sizeof(INSTANCE_MODELS) * InstanceModelNum);
    if (!InstanceModels) {
        DumpMessage("ERROR", "Can't alloc memory for instance models!");
        QuitGame();
        return;
    }

    // fill instance model structure

    for (i = 0; i < InstanceModelNum; i++) {
        memcpy(InstanceModels[i].Name, names[i], MAX_INSTANCE_FILENAME);
        InstanceModels[i].Name[MAX_INSTANCE_FILENAME - 1] = 0;
        //
        //        sprintf(buf, "levels\\%s\\%s.prm", CurrentLevelInfo.Dir, names[i]);
        sprintf(buf, "%s\\%s.prm", CurrentLevelInfo.szDir, names[i]);
        //$END_MODIFICATIONS
        InstanceModels[i].Count = LoadModel(buf, InstanceModels[i].Models, 0, MAX_INSTANCE_LOD,
                                            LOADMODEL_OFFSET_TPAGE, CurrentLevelInfo.InstanceRGBper);

        // - first pass at resource loading
        // get resource pointers from world resource bundle

#ifdef SHIPPING
// Shipping version does not need exporter code.
#else
        else {
            extern HRESULT ExportInstanceModel(INT InstanceModelIndex, CHAR * file, MODEL * m,
                                               INT ModelCount);
            ExportInstanceModel(i, buf, InstanceModels[i].Models, InstanceModels[i].Count);
        }
#endif
        //$END_ADDITION

        // Load collision skin if it exists
        //
        //        sprintf(buf, "levels\\%s\\%s.ncp", CurrentLevelInfo.Dir, names[i]);
        sprintf(buf, "%s\\%s.ncp", CurrentLevelInfo.szDir, names[i]);
        //$END_MODIFICATIONS
        if ((fp = fopen(buf, "rb")) != NULL) {
            InstanceModels[i].CollPoly = LoadNewCollPolys(fp, &InstanceModels[i].NCollPolys);
            fclose(fp);
        } else {
            InstanceModels[i].CollPoly = NULL;
            InstanceModels[i].NCollPolys = 0;
        }
    }
}

//////////////////////////
// free instance models //
//////////////////////////

void FreeInstanceModels(void) {
    FrInvalidateStaticInstances();
    long i;

    for (i = 0; InstanceModels && i < InstanceModelNum; i++) {
        DestroyCollPolys(InstanceModels[i].CollPoly);
        InstanceModels[i].CollPoly = NULL;
        InstanceModels[i].NCollPolys = 0;
        FreeModel(InstanceModels[i].Models, InstanceModels[i].Count);
    }

    free(InstanceModels);
    InstanceModels = NULL;
    InstanceModelNum = 0;
}

////////////////////////
// free instance rgbs //
////////////////////////

void FreeInstanceRGBs(void) {
    long i;

    for (i = 0; i < InstanceNum; i++) {
        FreeOneInstanceRGB(&Instances[i]);
    }
}

//////////////////////////////
// free one instances RGB's //
//////////////////////////////

void FreeOneInstanceRGB(INSTANCE* inst) {
    if (!InstanceModels || inst->Model >= InstanceModelNum) return;
    long i;

    for (i = 0; i < InstanceModels[inst->Model].Count; i++) {
        free(inst->rgb[i]);
    }
}

/////////////////////////////
// alloc one instances rgb //
/////////////////////////////

void AllocOneInstanceRGB(INSTANCE* inst) {
    FrInvalidateStaticInstances();
    long i, j, k, col;
    MODEL* model;

    // step through each LOD

    for (i = 0; i < InstanceModels[inst->Model].Count; i++) {

        // alloc RGB space

        model = &InstanceModels[inst->Model].Models[i];
        inst->rgb[i] = (POLY_RGB*)malloc(sizeof(POLY_RGB) * model->PolyNum);
        if (!inst->rgb[i]) {
            DumpMessage("ERROR", "Can't alloc memory for Instance RGB");
            QuitGame();
            return;
        }

        // get model RGB

        for (j = 0; j < model->PolyNum; j++) {
            for (k = 0; k < (model->PolyPtr[j].Type & POLY_QUAD ? 4 : 3); k++) {
                if (inst->Flag & INSTANCE_HIDE) {
                    *(long*)&inst->rgb[i][j].rgb[k] = CurrentLevelInfo.FogColor;
                } else {
                    inst->rgb[i][j].rgb[k].a = model->PolyRGB[j].rgb[k].a;

                    col = model->PolyRGB[j].rgb[k].r * (inst->r + 128) / 128;
                    if (col > 255)
                        col = 255;
                    inst->rgb[i][j].rgb[k].r = (unsigned char)col;

                    col = model->PolyRGB[j].rgb[k].g * (inst->g + 128) / 128;
                    if (col > 255)
                        col = 255;
                    inst->rgb[i][j].rgb[k].g = (unsigned char)col;

                    col = model->PolyRGB[j].rgb[k].b * (inst->b + 128) / 128;
                    if (col > 255)
                        col = 255;
                    inst->rgb[i][j].rgb[k].b = (unsigned char)col;
                }
            }
        }
    }
}

////////////////////////////////////////////
// set instance bounding boxes + VisiMask //
////////////////////////////////////////////

void SetInstanceBoundingBoxes(INSTANCE* inst) {
    long j;
    MODEL* model;
    FrVector3 vec;

    // get model
    model = InstanceModels[inst->Model].Models;

    // transform all model verts to find bounding box

    inst->Box.Xmin = inst->Box.Ymin = inst->Box.Zmin = 999999;
    inst->Box.Xmax = inst->Box.Ymax = inst->Box.Zmax = -999999;

    for (j = 0; j < model->VertNum; j++) {
        RotTransVector(&inst->WorldMatrix, &inst->WorldPos, (FrVector3*)&model->VertPtr[j].x, &vec);

        if (vec.v[X] < inst->Box.Xmin)
            inst->Box.Xmin = vec.v[X];
        if (vec.v[X] > inst->Box.Xmax)
            inst->Box.Xmax = vec.v[X];
        if (vec.v[Y] < inst->Box.Ymin)
            inst->Box.Ymin = vec.v[Y];
        if (vec.v[Y] > inst->Box.Ymax)
            inst->Box.Ymax = vec.v[Y];
        if (vec.v[Z] < inst->Box.Zmin)
            inst->Box.Zmin = vec.v[Z];
        if (vec.v[Z] > inst->Box.Zmax)
            inst->Box.Zmax = vec.v[Z];
    }

    // set visi mask

    inst->VisiMask = SetObjectVisiMask(&inst->Box);
}

/////////////////////////////////////////////////////////////////////
//
// BuildInstanceCollPolys:
//
/////////////////////////////////////////////////////////////////////

void BuildInstanceCollPolys() {
    int iInst, iPoly, nInstCollPolys;
    INSTANCE* instance;
    INSTANCE_MODELS* instModel;
    NEWCOLLPOLY *worldPoly, *instModelPoly;

    COL_NInstanceCollPolys = 0;
    // Count number of collision polys needed for instances
    for (iInst = 0; iInst < InstanceNum; iInst++) {
        instance = &Instances[iInst];

        if (!instance->Priority && !RenderSettings.Instance)
            continue; // skip if turned off

        COL_NInstanceCollPolys += InstanceModels[instance->Model].NCollPolys;
    }

    // Allocate space for the instance polys
    if (COL_NInstanceCollPolys > 0) {
        COL_InstanceCollPoly = CreateCollPolys(COL_NInstanceCollPolys);
    } else {
        COL_InstanceCollPoly = NULL;
    }

    // Transform models collision polys into world coords and store in array
    nInstCollPolys = 0;
    for (iInst = 0; iInst < InstanceNum; iInst++) {
        instance = &Instances[iInst];

        if (!instance->Priority && !RenderSettings.Instance)
            continue; // skip if turned off

        instModel = &InstanceModels[instance->Model];

        // Store pointer for the world collision polys for this instance
        instance->NCollPolys = instModel->NCollPolys;
        if (instModel->NCollPolys > 0) {
            instance->CollPoly = &COL_InstanceCollPoly[nInstCollPolys];
        } else {
            instance->CollPoly = NULL;
        }

        // Do the actual copying and transformation
        for (iPoly = 0; iPoly < instModel->NCollPolys; iPoly++) {
            worldPoly = &COL_InstanceCollPoly[nInstCollPolys++];
            instModelPoly = &instModel->CollPoly[iPoly];

            worldPoly->Type = instModelPoly->Type;
            worldPoly->Material = instModelPoly->Material;
            RotTransPlane(&instModelPoly->Plane, &instance->WorldMatrix, &instance->WorldPos,
                          &worldPoly->Plane);
            RotTransPlane(&instModelPoly->EdgePlane[0], &instance->WorldMatrix, &instance->WorldPos,
                          &worldPoly->EdgePlane[0]);
            RotTransPlane(&instModelPoly->EdgePlane[1], &instance->WorldMatrix, &instance->WorldPos,
                          &worldPoly->EdgePlane[1]);
            RotTransPlane(&instModelPoly->EdgePlane[2], &instance->WorldMatrix, &instance->WorldPos,
                          &worldPoly->EdgePlane[2]);
            if (IsPolyQuad(instModelPoly)) {
                RotTransPlane(&instModelPoly->EdgePlane[3], &instance->WorldMatrix, &instance->WorldPos,
                              &worldPoly->EdgePlane[3]);
            }
            ////$CPRINCE_REMOVAL -- I don't think we actually need this.  (It was added as a precaution,
            /// before we got the updated code from Acclaim.)
            //
            // //
            //            else
            //            {
            //                worldPoly->EdgePlane[3].v[0] =
            //                worldPoly->EdgePlane[3].v[1] =
            //                worldPoly->EdgePlane[3].v[2] =
            //                worldPoly->EdgePlane[3].v[3] = 0.0f;
            //            }
            // //$END_ADDITION

            RotTransBBox(&instModelPoly->BBox, &instance->WorldMatrix, &instance->WorldPos, &worldPoly->BBox);

            worldPoly->Type |= (instance->Flag & INSTANCE_NO_OBJECT_COLLISION ? CAMERA_ONLY : 0);
            worldPoly->Type |= (instance->Flag & INSTANCE_NO_CAMERA_COLLISION ? OBJECT_ONLY : 0);
        }
    }
}
