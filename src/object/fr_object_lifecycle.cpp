#include "system/fr_system_pointer_types.h"
#include "system/fr_system_engine_headers.h"
static OBJECT* s_NextFreeObj;
// Object slots remain stable for replay and network IDs. Allocation moves slots
// between linked lists; it must not compact or reorder the backing array.
OBJECT* OBJ_ObjectList;
OBJECT* OBJ_ObjectTail;
long OBJ_NumObjects, ReplayID, MinReplayID;
DWORD GlobalIDCounter;
BBOX OutOfBoundsBox;
long OBJ_InitObjSys(void) {
    long ii;

    OBJ_ObjectList = (OBJECT*)calloc(MAX_OBJECTS, sizeof(OBJECT));
    s_NextFreeObj = OBJ_ObjectList;

    OBJ_ObjectList[0].prev = NULL; // Setup first object in linked list
    OBJ_ObjectList[0].next = &(OBJ_ObjectList[1]);

    for (ii = 1; ii < (MAX_OBJECTS - 1); ii++) // Initialise bulk of object list links
    {
        OBJ_ObjectList[ii].prev = &(OBJ_ObjectList[ii - 1]);
        OBJ_ObjectList[ii].next = &(OBJ_ObjectList[ii + 1]);
    }
    // Initialise last object
    OBJ_ObjectList[MAX_OBJECTS - 1].prev = &(OBJ_ObjectList[MAX_OBJECTS - 2]);
    OBJ_ObjectList[MAX_OBJECTS - 1].next = NULL;

    // initialise object IDs
    for (ii = 0; ii < MAX_OBJECTS; ii++) {
        OBJ_ObjectList[ii].ObjID = ii;
    }

    OBJ_NumObjects = 0;
    OBJ_ObjectHead = NULL;
    OBJ_ObjectTail = NULL;

    ReplayID = 0;
    MinReplayID = 0;

    return (1); // Success
}
void OBJ_KillObjSys(void) {
    if (OBJ_ObjectList != NULL) {
        while (OBJ_ObjectHead) // free all alive objects
        {
            OBJ_FreeObject(OBJ_ObjectHead);
        }

        free(OBJ_ObjectList);
    }

    OBJ_ObjectList = NULL;
    OBJ_ObjectHead = NULL;
    OBJ_ObjectTail = NULL;
    s_NextFreeObj = NULL;

    OBJ_NumObjects = 0;
}
OBJECT* OBJ_AllocObject(void) {
    OBJECT* newobj;

    newobj = s_NextFreeObj;
    if (newobj == NULL) {
        return (NULL); // Could not allocate object (buffer full)
    }

    s_NextFreeObj = s_NextFreeObj->next; // Update free object list
    if (s_NextFreeObj != NULL) {
        s_NextFreeObj->prev = NULL;
    }

    newobj->prev = OBJ_ObjectTail;

    if (OBJ_ObjectHead == NULL) {
        OBJ_ObjectHead = newobj; // newobj is the first to be allocated
    } else {
        OBJ_ObjectTail->next = newobj;
    }
    OBJ_ObjectTail = newobj;

    newobj->next = NULL;

    // Set some defaults
    newobj->player = NULL;
    newobj->flag.IsInGrid = 0; // Mark object as not in grid yet
    newobj->Data = NULL;
    newobj->Field = NULL;
    newobj->FieldPriority = FIELD_PRIORITY_MIN; // Default - affected by all fields
    newobj->creator = NULL;
    newobj->objref = NULL;
    newobj->OutOfBounds = NULL;
    newobj->SparkGen = NULL;
    newobj->Light = NULL;
    newobj->Light2 = NULL;
#ifdef OLD_AUDIO
    newobj->Sfx3D = NULL;
#else  // !OLD_AUDIO
    newobj->pSfxInstance = NULL;
#endif // !OLD_AUDIO
    newobj->movementHandler = NULL;
    newobj->collisionHandler = NULL;
    newobj->aihandler = NULL;
    newobj->renderhandler = NULL;
    newobj->freehandler = NULL;
    newobj->replayhandler = NULL;
    newobj->remotehandler = NULL;
    newobj->GlobalID = INVALID_GLOBAL_ID;
    newobj->ServerControlled = FALSE;

    newobj->CamLength = ONE;

    newobj->ReplayStoreInfo.Timer = ZERO;
    newobj->ReplayStoreInfo.ID = ReplayID++;
    newobj->ReplayStoreInfo.Status = 0;
    SetVec(&newobj->ReplayStoreInfo.Pos, LARGEDIST, LARGEDIST, LARGEDIST);

    SetObjectAnimation(newobj, NULL);

    newobj->Grids[0] = NULL;
    newobj->Grids[1] = NULL;
    newobj->Grids[2] = NULL;
    newobj->Grids[3] = NULL;
    newobj->PrevGridObj = NULL;
    newobj->NextGridObj = NULL;
    newobj->GridIndex = -1;

    OBJ_NumObjects++;

#if DEBUG

    if (OBJ_NumObjects > 32) {
        printf("Too many objects!!!\n");
        exit(0);
    }
#endif

    return (newobj);
}
long OBJ_FreeObject(OBJECT* Obj) {
    // The frontend also runs car controls. Never leave its catch-up logic
    // pointing into a released/reused race object after returning to the lobby.
    if (FoxObj == Obj)
        FoxObj = NULL;

    // Free ram allocated in object
    if (Obj->freehandler) {
        Obj->freehandler(Obj);
    }

    if (Obj->SparkGen) {
        // FreeSparkGen(Obj->SparkGen);
        Obj->SparkGen = NULL;
    }

#ifdef OLD_AUDIO
    if (Obj->Sfx3D) {
        FreeSfx3D(Obj->Sfx3D);
    }
#else  // !OLD_AUDIO
    if (Obj->pSfxInstance) {
        g_SoundEngine.ReturnInstance(Obj->pSfxInstance);
        Obj->pSfxInstance = NULL;
    }
#endif // !OLD_AUDIO

    if (Obj->Light) {
        FreeLight(Obj->Light);
    }

    if (Obj->Light2) {
        FreeLight(Obj->Light2);
    }

    if (Obj->Data) {
        free(Obj->Data);
        Obj->Data = NULL;
    }

    if (Obj->Field) {
        RemoveField(Obj->Field);
        Obj->Field = NULL;
    }

    // Free the collision skin if necessary
    FreeCollSkin(&Obj->body.CollSkin);
    if (IsBodySphere(&Obj->body)) {
        {
            free(Obj->body.CollSkin.Sphere);
        }
        Obj->body.CollSkin.Sphere = NULL;
        Obj->body.CollSkin.NSpheres = 0;
    }

    if (Obj->GridIndex != -1) {
        RemoveObjectFromGrid(Obj, &COL_CollGrid[Obj->GridIndex]);
    }

    // Nullify all the handlers
    Obj->renderhandler = NULL;
    Obj->movementHandler = NULL;
    Obj->collisionHandler = NULL;
    Obj->defaultmovehandler = NULL;
    Obj->defaultcollhandler = NULL;
    Obj->aihandler = NULL;
    Obj->freehandler = NULL;

    if (Obj->prev != NULL) // Update next and prev pointers of adjacent objects
    {                      // to close up list
        (Obj->prev)->next = Obj->next;
    } else {
        OBJ_ObjectHead = Obj->next;
    }

    if (Obj->next != NULL) {
        (Obj->next)->prev = Obj->prev;
    } else {
        OBJ_ObjectTail = Obj->prev;
    }

    if (s_NextFreeObj != NULL) // Add object to free list
    {
        s_NextFreeObj->prev = Obj;
    }

    Obj->next = s_NextFreeObj;
    Obj->prev = NULL;
    s_NextFreeObj = Obj;

    OBJ_NumObjects--;

    return (1);
}
void MoveObjectToHead(OBJECT* obj) {
    Assert(obj != NULL);

    // Remove object from the list
    if (obj->prev != NULL) {
        (obj->prev)->next = obj->next;
    } else {
        // Already head of list
        return;
    }
    if (obj->next != NULL) {
        (obj->next)->prev = obj->prev;
    } else {
        OBJ_ObjectTail = obj->prev;
    }

    // Insert at head of list
    if (OBJ_ObjectHead != NULL) {
        OBJ_ObjectHead->prev = obj;
    }
    obj->next = OBJ_ObjectHead;
    obj->prev = NULL;
    OBJ_ObjectHead = obj;
}
OBJECT* CreateObject(FrVector3* pos, FrMatrix3* mat, long ID, FrObjectInitArg* flags) {
    OBJECT* obj;

    // legal object?

    if (ID >= OBJECT_TYPE_MAX) {
#if DEBUG && defined(_N64)
        printf("... object ID:%d not recognized.\n", ID);
#endif
        return NULL;
    }
    // get object slot

    obj = OBJ_AllocObject();
    if (!obj)
        return NULL;

    // set defaults

    obj->flag.Draw = TRUE;
    obj->flag.Move = TRUE;

    obj->renderflag.envmap = TRUE;
    obj->renderflag.envgood = FALSE;
    obj->renderflag.envonly = FALSE;
    obj->renderflag.light = TRUE;
    obj->renderflag.litsimple = FALSE;
    obj->renderflag.reflect = TRUE;
    obj->renderflag.fog = TRUE;
    obj->renderflag.glare = FALSE;
    obj->renderflag.meshfx = TRUE;
    obj->renderflag.shadow = FALSE;

    obj->EnvOffsetX = 0.0f;
    obj->EnvOffsetY = 0.0f;
    obj->EnvScale = 1.0f;

    obj->objref = NULL;
    obj->priority = 0;
    obj->Type = ID;
    obj->EnvRGB = 0x808080;
    obj->DefaultModel = -1;
    obj->CollType = COLL_TYPE_NONE;
    obj->Light = NULL;
    obj->Light2 = NULL;
    obj->Field = NULL;
#ifdef OLD_AUDIO
    obj->Sfx3D = NULL;
#else  // !OLD_AUDIO
    obj->pSfxInstance = NULL;
#endif // !OLD_AUDIO

    obj->aihandler = NULL;
    obj->collisionHandler = NULL;
    obj->movementHandler = NULL;
    obj->renderhandler = (RENDER_HANDLER)RenderObject;
    obj->freehandler = NULL;
    obj->remotehandler = NULL;
    obj->ServerControlled = FALSE;
    obj->GlobalID = INVALID_GLOBAL_ID;

    // Set up safe default values for the body

    InitBodyDefault(&obj->body);

    // initialise position and orientation from mapped object

    SetBodyPos(&obj->body, pos, mat);

    // alloc required data

    obj->Data = NULL;
    if (ObjInitData[ID].AllocSize) {
        obj->Data = malloc(ObjInitData[ID].AllocSize);
        if (!obj->Data) {
            OBJ_FreeObject(obj);
            return NULL;
        }
    }

    // call setup function

    if ((!ObjInitData[ID].InitFunc) || (!ObjInitData[ID].InitFunc(obj, flags))) {
// Debug Code to find out differents error.
//-----------------------------------------
#if DEBUG && defined(_N64)
        if ((ID != OBJECT_TYPE_PICKUP) && (ID != OBJECT_TYPE_3DSOUND) && (ID != OBJECT_TYPE_STAR)) {
            unsigned i;
            char* pcError = s_NameObjectType[ID];
            for (i = 0; i < s_uNErrors && s_apErrors[i] != pcError; i++)
                ;
            if (i == s_uNErrors) {
                s_apErrors[s_uNErrors++] = pcError;
                printf("WARNING: object %s not created. ID %d\n", s_NameObjectType[ID], ID);
            }
        }
#endif
        OBJ_FreeObject(obj);
        return NULL;
    }

    // Move to head of list if object can collide with others
    if (obj->body.CollSkin.AllowObjColls) {
        MoveObjectToHead(obj);
    }

    // return created object

    return obj;
}
OBJECT* OBJ_GetObjectWithReplayID(unsigned long replayID) {
    OBJECT* obj;

    for (obj = OBJ_ObjectHead; obj != NULL; obj = obj->next) {
        if (obj->ReplayStoreInfo.ID == replayID)
            return obj;
    }
    return NULL;
}
