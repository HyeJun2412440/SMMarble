#include "smm_common.h"
#include "smm_object.h"
#include <string.h>

/* Only this file needs to know how a game object is laid out. */
typedef struct {
    smmKind kind;
    char name[MAX_CHARNAME];
    int type;
    int credit;
    int energy;
    int grade;
} smmObject;

static const char nodeNames[MAX_NODETYPE][16] = {
    "lecture", "restaurant", "laboratory", "home", "gotoLab", "foodChance", "festival"
};
static const char gradeNames[MAX_GRADE][3] = {
    "A+", "A0", "A-", "B+", "B0", "B-", "C+", "C0", "C-"
};
static const float gradeScores[MAX_GRADE] = {
    4.3f, 4.0f, 3.7f, 3.4f, 3.0f, 2.7f, 2.4f, 2.0f, 1.7f
};

void *smmObj_genObject(smmKind kind, const char *name, int type,
                       int credit, int energy, int grade)
{
    if (!name || strlen(name) >= MAX_CHARNAME)
        return NULL;
    smmObject *object = malloc(sizeof *object);
    if (object) {
        object->kind = kind;
        strcpy(object->name, name);
        object->type = type;
        object->credit = credit;
        object->energy = energy;
        object->grade = grade;
    }
    return object;
}

const char *smmObj_getName(const void *object)
{
    const smmObject *item = object;
    return item->name;
}

int smmObj_getNdType(const void *object)
{
    const smmObject *item = object;
    return item->kind == OBJ_NODE ? item->type : -1;
}

int smmObj_getCredit(const void *object)
{
    const smmObject *item = object;
    return item->credit;
}

int smmObj_getEnergy(const void *object)
{
    const smmObject *item = object;
    return item->energy;
}

int smmObj_getGrade(const void *object)
{
    const smmObject *item = object;
    return item->kind == OBJ_GRADE ? item->grade : -1;
}

const char *smmObj_getNodeName(int type)
{
    return type >= 0 && type < MAX_NODETYPE ? nodeNames[type] : "?";
}

const char *smmObj_getGradeName(int grade)
{
    return grade >= 0 && grade < MAX_GRADE ? gradeNames[grade] : "?";
}

float smmObj_getGradeScore(int grade)
{
    return grade >= 0 && grade < MAX_GRADE ? gradeScores[grade] : 0.0f;
}
