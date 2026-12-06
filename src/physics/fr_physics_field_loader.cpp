#include "system/fr_system_engine_headers.h"
#include "editor/fr_editor_field.h"
bool LoadLevelFields() {
    int iField;
    long nFields;
    REAL rad;
    BBOX bBox;
    FILE* fp;
    FILE_FIELD fileField;
    LEVELINFO* levelInfo = GetLevelInfo(GameSettings.Level);

    // open the file
    fp = fopen(GetLevelFilename("fld", FILENAME_MAKE_BODY), "rb");
    if (fp == NULL) {
        return FALSE;
    }

    // get the number of fields
    if (fread(&nFields, sizeof(long), 1, fp) < 1) {
        fclose(fp);
        return FALSE;
    }

    if (nFields < 1) {
        fclose(fp);
        return TRUE;
    }

    // Allocate space for the positions and matrices
    LEV_LevelFieldPos = (FrVector3*)malloc(sizeof(FrVector3) * nFields);
    LEV_LevelFieldMat = (FrMatrix3*)malloc(sizeof(FrMatrix3) * nFields);

    // Read in all the fields
    for (iField = 0; iField < nFields; iField++) {

        if (fread(&fileField, sizeof(FILE_FIELD), 1, fp) < 1) {
            fclose(fp);
            return FALSE;
        }

        // Set the position and matrix in the array
        CopyVec(&fileField.Pos, &LEV_LevelFieldPos[iField]);
        CopyMat(&fileField.Matrix, &LEV_LevelFieldMat[iField]);

        // Create the field
        switch (fileField.Type) {

            case FILE_FIELD_TYPE_LINEAR:
                rad =
                    (REAL)sqrt(fileField.Size[0] * fileField.Size[0] + fileField.Size[1] * fileField.Size[1] +
                               fileField.Size[2] * fileField.Size[2]);
                SetBBox(&bBox, -rad, rad, -rad, rad, -rad, rad);
                AddLinearField(FIELD_PARENT_NONE, FIELD_PRIORITY_MAX, &LEV_LevelFieldPos[iField],
                               &LEV_LevelFieldMat[iField], &bBox, (FrVector3*)&fileField.Size, &fileField.Dir,
                               fileField.Mag, fileField.Damping, FIELD_FORCE);
                break;

            case FILE_FIELD_TYPE_ORIENTATION:
                rad =
                    (REAL)sqrt(fileField.Size[0] * fileField.Size[0] + fileField.Size[1] * fileField.Size[1] +
                               fileField.Size[2] * fileField.Size[2]);
                SetBBox(&bBox, -rad, rad, -rad, rad, -rad, rad);
                AddOrientationField(FIELD_PARENT_NONE, FIELD_PRIORITY_MAX, &LEV_LevelFieldPos[iField],
                                    &LEV_LevelFieldMat[iField], &bBox, (FrVector3*)&fileField.Size,
                                    &fileField.Dir, fileField.Mag, fileField.Damping);
                break;

            case FILE_FIELD_TYPE_VELOCITY:
                rad =
                    (REAL)sqrt(fileField.Size[0] * fileField.Size[0] + fileField.Size[1] * fileField.Size[1] +
                               fileField.Size[2] * fileField.Size[2]);
                SetBBox(&bBox, -rad, rad, -rad, rad, -rad, rad);
                AddVelocityField(FIELD_PARENT_NONE, FIELD_PRIORITY_MAX, &LEV_LevelFieldPos[iField],
                                 &LEV_LevelFieldMat[iField], &bBox, (FrVector3*)&fileField.Size,
                                 &fileField.Dir, fileField.Mag);
                break;

            case FILE_FIELD_TYPE_SPHERICAL:
                rad = fileField.RadEnd;
                SetBBox(&bBox, -rad, rad, -rad, rad, -rad, rad);
                AddSphericalField(FIELD_PARENT_NONE, FIELD_PRIORITY_MAX, &LEV_LevelFieldPos[iField],
                                  fileField.RadStart, fileField.RadEnd, fileField.GradStart,
                                  fileField.GradEnd);
                break;

            case FILE_FIELD_TYPE_WIND:
                SetBBox(&bBox, -LARGEDIST, LARGEDIST, -LARGEDIST, LARGEDIST, -LARGEDIST, LARGEDIST);
                FLD_WindField = AddLinearField(FIELD_PARENT_NONE, FIELD_PRIORITY_MIN, &ZeroVector, &Identity,
                                               &bBox, &FLD_WindSize, &fileField.Dir, fileField.Mag,
                                               fileField.Damping, FIELD_FORCE);

                GenerateWindFieldData(FLD_WindField);

            default:
                break;
        }
    }

    fclose(fp);
    return TRUE;
}
