#ifndef smm_object_h
#define smm_object_h

#define SMMNODE_TYPE_LECTURE     0
#define SMMNODE_TYPE_RESTAURANT  1
#define SMMNODE_TYPE_LABORATORY  2
#define SMMNODE_TYPE_HOME        3
#define SMMNODE_TYPE_GOTOLAB     4
#define SMMNODE_TYPE_FOODCHANCE  5
#define SMMNODE_TYPE_FESTIVAL    6
#define MAX_NODETYPE             7

#define SMMGRADE_A_PLUS  0
#define SMMGRADE_A_ZERO  1
#define SMMGRADE_A_MINUS 2
#define SMMGRADE_B_PLUS  3
#define SMMGRADE_B_ZERO  4
#define SMMGRADE_B_MINUS 5
#define SMMGRADE_C_PLUS  6
#define SMMGRADE_C_ZERO  7
#define SMMGRADE_C_MINUS 8
#define MAX_GRADE        9

typedef enum { OBJ_NODE, OBJ_FOOD, OBJ_FESTIVAL, OBJ_GRADE } smmKind;

void *smmObj_genObject(smmKind kind, const char *name, int type,
                       int credit, int energy, int grade);
const char *smmObj_getName(const void *object);
int smmObj_getNdType(const void *object);
int smmObj_getCredit(const void *object);
int smmObj_getEnergy(const void *object);
int smmObj_getGrade(const void *object);
const char *smmObj_getNodeName(int type);
const char *smmObj_getGradeName(int grade);
float smmObj_getGradeScore(int grade);

#endif
