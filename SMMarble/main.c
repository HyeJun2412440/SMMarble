#include "smm_common.h"
#include "smm_database.h"
#include "smm_object.h"
#include <ctype.h>
#include <errno.h>
#include <string.h>
#include <time.h>
#ifdef _WIN32
#include <windows.h>
#else
#include <sys/ioctl.h>
#include <unistd.h>
#endif

#define BOARDFILEPATH "marbleBoardConfig.txt"
#define FOODFILEPATH  "marbleFoodConfig.txt"
#define FESTFILEPATH  "marbleFestConfig.txt"
#define BASE_FESTFILEPATH "marbleFestivalConfig.txt"

typedef struct {
    char name[MAX_CHARNAME];
    int position;
    int energy;
    int credit;
    int experimentTarget; /* zero means free to move */
    int graduated;
} Player;

static Player *players;
static int playerCount;
#define HOME_INDEX 0
static int labIndex = -1;

static void cleanup(void)
{
    for (int list = 0; list < LISTNO_OFFSET_GRADE + MAX_PLAYER; ++list) {
        int count = smmdb_len(list);
        if (count > 0) {
            /* Keep the base database's cursor at the head while removing tails. */
            smmdb_getData(list, 0);
            for (int i = count - 1; i >= 0; --i)
                smmdb_deleteData(list, i);
        }
    }
    free(players);
}

/* The list owns each object after a successful append. */
static int storeObject(int list, void *object)
{
    if (object && smmdb_addTail(list, object) == 0)
        return 1;
    free(object);
    fprintf(stderr, "[ERROR] Failed to store a game object.\n");
    return 0;
}

static int loadConfig(const char *path, int list)
{
    FILE *fp = fopen(path, "r");
    if (!fp && errno == ENOENT && list == LISTNO_FESTCARD) {
        path = BASE_FESTFILEPATH;
        fp = fopen(path, "r");
    }
    if (!fp) {
        fprintf(stderr, "[ERROR] Failed to open %s. Run from the project folder.\n", path);
        return 0;
    }

    const char *labels[] = {"board", "food card", "festival card"};
    const char *totals[] = {"board nodes", "food cards", "festival cards"};
    printf("Reading %s component......\n", labels[list]);
    int ok = 1;
    int fields;
    for (;;) {
        char name[MAX_CHARNAME];
        int type = 0, credit = 0, energy = 0;
        smmKind kind;
        int index = smmdb_len(list);
        if (list == LISTNO_NODE) {
            fields = fscanf(fp, "%199s %d %d %d", name, &type, &credit, &energy);
            if (fields != 4)
                break;
            if (type < 0 || type >= MAX_NODETYPE) {
                ok = 0;
                break;
            }
            if (index == HOME_INDEX && type != SMMNODE_TYPE_HOME) {
                fputs("[ERROR] The first board node must be home (type 3).\n", stderr);
                ok = 0;
                break;
            }
            if (type == SMMNODE_TYPE_LABORATORY)
                labIndex = index;
            kind = OBJ_NODE;
            printf(" => %d. %s (%s), credit:%d, energy:%d\n",
                   index, name, smmObj_getNodeName(type), credit, energy);
        } else if (list == LISTNO_FOODCARD) {
            fields = fscanf(fp, "%199s %d", name, &energy);
            if (fields != 2)
                break;
            kind = OBJ_FOOD;
            printf(" => %d. %s, charge:%d\n", index, name, energy);
        } else {
            fields = fscanf(fp, "%199s", name);
            if (fields != 1)
                break;
            kind = OBJ_FESTIVAL;
            printf(" => %d. %s\n", index, name);
        }
        if (!storeObject(list, smmObj_genObject(kind, name, type, credit, energy, 0))) {
            ok = 0;
            break;
        }
    }
    ok = ok && fields == EOF && !ferror(fp) && smmdb_len(list) > 0;
    fclose(fp);
    if (!ok) {
        fprintf(stderr, "[ERROR] Check %s near entry %d.\n", path, smmdb_len(list) + 1);
        return 0;
    }
    printf("Total number of %s : %d\n\n", totals[list], smmdb_len(list));
    return 1;
}

/* Read one whole turn command, including an empty line for Enter. */
static int readLine(char line[MAX_CHARNAME])
{
    fflush(stdout);
    if (!fgets(line, MAX_CHARNAME, stdin))
        exit(ferror(stdin) ? EXIT_FAILURE : EXIT_SUCCESS);
    size_t end = strcspn(line, "\r\n");
    if (line[end] == '\0') {
        int ch = getchar();
        if (ch != '\n' && ch != EOF) {
            do { ch = getchar(); } while (ch != '\n' && ch != EOF);
            line[0] = '\0';
            return 0;
        }
    }
    line[end] = '\0';
    return 1;
}

static void generatePlayers(int n, int initEnergy)
{
    playerCount = n;
    players = calloc((size_t)n, sizeof *players);
    if (!players) {
        fputs("[ERROR] Failed to create players.\n", stderr);
        exit(EXIT_FAILURE);
    }
    for (int i = 0; i < n; ++i) {
        do {
            printf("Input player %d name :", i + 1);
        } while (!readLine(players[i].name) ||
                 players[i].name[strspn(players[i].name, " \t")] == '\0');
        players[i].position = HOME_INDEX;
        players[i].energy = initEnergy;
    }
}

static float calcAverageGrade(int player)
{
    int list = LISTNO_OFFSET_GRADE + player;
    float points = 0.0f;
    int credits = 0;
    for (int i = 0; i < smmdb_len(list); ++i) {
        const void *record = smmdb_getData(list, i);
        int credit = smmObj_getCredit(record);
        points += credit * smmObj_getGradeScore(smmObj_getGrade(record));
        credits += credit;
    }
    return credits ? points / credits : 0.0f;
}

static void printGrades(int player)
{
    int list = LISTNO_OFFSET_GRADE + player;
    printf("--> Printing player %s's grade (average %f) :::: \n",
           players[player].name, calcAverageGrade(player));
    for (int i = 0; i < smmdb_len(list); ++i) {
        const void *record = smmdb_getData(list, i);
        printf("  => %s (credit:%d) : %s\n", smmObj_getName(record),
               smmObj_getCredit(record), smmObj_getGradeName(smmObj_getGrade(record)));
    }
}

static const void *findGrade(int player, const char *lectureName)
{
    int list = LISTNO_OFFSET_GRADE + player;
    for (int i = 0; i < smmdb_len(list); ++i) {
        const void *record = smmdb_getData(list, i);
        if (strcmp(smmObj_getName(record), lectureName) == 0)
            return record;
    }
    return NULL;
}

static void takeLecture(int player, const void *node)
{
    Player *p = &players[player];
    const char *name = smmObj_getName(node);
    int cost = smmObj_getEnergy(node);
    int credit = smmObj_getCredit(node);
    char choice[MAX_CHARNAME];
    for (;;) {
        printf("   -> Lecture %s (credit:%d, energy:%d) starts! are you going to join? or drop? :",
               name, credit, cost);
        readLine(choice);
        if (strcmp(choice, "drop") == 0) {
            printf("   -> Player %s drops the lecture %s!\n", p->name, name);
            return;
        }
        if (strcmp(choice, "join") == 0)
            break;
        puts("   -> invalid input! input \"drop\" or \"join\"!");
    }
    if (p->energy < cost) {
        printf("   -> %s is too hungry to take the lecture %s (remained:%d, required:%d)\n",
               p->name, name, p->energy, cost);
    } else if (findGrade(player, name)) {
        printf("   -> %s has already taken the lecture %s!!\n", p->name, name);
    } else {
        int grade = rand() % MAX_GRADE;
        void *record = smmObj_genObject(OBJ_GRADE, name, 0, credit, 0, grade);
        if (!storeObject(LISTNO_OFFSET_GRADE + player, record))
            exit(EXIT_FAILURE);
        p->credit += credit;
        p->energy -= cost;
        printf("   -> %s successfully takes the lecture %s with grade %s (average : %f), remained energy : %d)\n",
               p->name, name, smmObj_getGradeName(grade), calcAverageGrade(player), p->energy);
    }
}

/* Number the perimeter clockwise, starting at the upper left. */
static int boardIndex(int row, int col, int rows, int cols, int count)
{
    int index;
    if (row < 0 || row >= rows)
        return -1;
    if (row == 0)
        index = col;
    else if (col == cols - 1)
        index = cols - 1 + row;
    else if (row == rows - 1)
        index = cols - 1 + rows - 1 + (cols - 1 - col);
    else if (col == 0)
        index = count + (count % 2) - row;
    else
        return -1;
    return index < count ? index : -1;
}

static int terminalColumns(void)
{
#ifdef _WIN32
    CONSOLE_SCREEN_BUFFER_INFO info;
    if (GetConsoleScreenBufferInfo(GetStdHandle(STD_OUTPUT_HANDLE), &info))
        return info.srWindow.Right - info.srWindow.Left + 1;
#else
    struct winsize size;
    if (ioctl(STDOUT_FILENO, TIOCGWINSZ, &size) == 0 && size.ws_col)
        return size.ws_col;
#endif
    return 80;
}

static void repeatChar(int ch, int count)
{
    for (int i = 0; i < count; ++i)
        putchar(ch);
}

/* Wrap the UTF-8 Korean names without splitting a syllable between lines. */
static size_t namePart(const char *name, int width, int *used)
{
    size_t n = 0;
    *used = 0;
    while (name[n]) {
        unsigned char first = (unsigned char)name[n];
        int columns = first < 128 ? 1 : 2;
        if (*used + columns > width)
            break;
        ++n;
        while (((unsigned char)name[n] & 0xc0) == 0x80)
            ++n;
        *used += columns;
    }
    return n;
}

#define BOARD_MAX_COLS 5

static void printBoard(void)
{
    int count = smmdb_len(LISTNO_NODE);
    int cols = count < 4 ? count : (count + 3) / 4 + 1;
    if (cols > BOARD_MAX_COLS)
        cols = BOARD_MAX_COLS;
    int rows = count < 4 ? 1 : (count + 1) / 2 - cols + 2;
    int width = (terminalColumns() - 2) / cols - 1;
    if (width > 14) width = 14;
    if (width < 4) width = 4;

    puts("\n[숙명마블]  우리집에서 시계 방향으로 이동");
    for (int row = 0; row <= rows; ++row) {
        const char *names[BOARD_MAX_COLS] = {0};
        char pieces[BOARD_MAX_COLS][MAX_PLAYER * 4 + 1] = {{0}};
        int indices[BOARD_MAX_COLS];
        int prevEdge = 0;
        int markerLines = 0;
        for (int col = 0; col < cols; ++col) {
            int index = boardIndex(row, col, rows, cols, count);
            indices[col] = index;
            int edge = index >= 0 || boardIndex(row - 1, col, rows, cols, count) >= 0;
            putchar(edge || prevEdge ? '+' : ' ');
            repeatChar(edge ? '-' : ' ', width);
            prevEdge = edge;
            if (index < 0)
                continue;
            names[col] = smmObj_getName(smmdb_getData(LISTNO_NODE, index));
            int tokens = 0;
            for (int p = 0; p < MAX_PLAYER && p < playerCount; ++p) {
                if (players[p].position == index) {
                    /* Four columns per piece so P10 always fits as one token. */
                    snprintf(pieces[col] + 4 * tokens, 5, "P%-3d", p + 1);
                    ++tokens;
                }
            }
            int perLine = width / 4;
            int lines = (tokens + perLine - 1) / perLine;
            if (lines > markerLines)
                markerLines = lines;
        }
        puts(prevEdge ? "+" : " ");
        if (row == rows)
            break;

        int more;
        do {
            more = 0;
            for (int col = 0; col < cols; ++col) {
                putchar(indices[col] >= 0 || (col && indices[col - 1] >= 0) ? '|' : ' ');
                int used = 0;
                if (names[col]) {
                    size_t n = namePart(names[col], width, &used);
                    fwrite(names[col], 1, n, stdout);
                    names[col] += n;
                    if (*names[col]) more = 1;
                }
                repeatChar(' ', width - used);
            }
            puts(indices[cols - 1] >= 0 ? "|" : " ");
        } while (more);

        int chunk = (width / 4) * 4;
        for (int line = 0; line < markerLines; ++line) {
            for (int col = 0; col < cols; ++col) {
                putchar(indices[col] >= 0 || (col && indices[col - 1] >= 0) ? '|' : ' ');
                const char *part = "";
                if (line * chunk < (int)strlen(pieces[col]))
                    part = pieces[col] + line * chunk;
                printf("%-*.*s", width, chunk, part);
            }
            puts(indices[cols - 1] >= 0 ? "|" : " ");
        }
    }
}

static void printPlayerStatus(void)
{
    const char *banner = "========================== PLAYER STATUS ==========================";
    puts(banner);
    for (int i = 0; i < playerCount; ++i) {
        const Player *p = &players[i];
        const void *node = smmdb_getData(LISTNO_NODE, p->position);
        printf("P%d %s at %d.%s%s, credit: %d, energy: %d\n", i + 1, p->name, p->position,
               smmObj_getName(node), p->experimentTarget ? "(exp.)" : "", p->credit, p->energy);
    }
    puts(banner);
}

static int rolldie(int player)
{
    char line[MAX_CHARNAME];
    printf(" Press any key to roll a die (press g to see grade): ");
    readLine(line);
    if (strcmp(line, "g") == 0)
        printGrades(player);
    return rand() % MAX_DIE + 1;
}

static void stepForward(Player *p)
{
    p->position = (p->position + 1) % smmdb_len(LISTNO_NODE);
    const void *node = smmdb_getData(LISTNO_NODE, p->position);
    printf("  => Jump to %s\n", smmObj_getName(node));
    if (p->position == HOME_INDEX) {
        int charge = smmObj_getEnergy(node);
        p->energy += charge;
        printf("   -> returned to HOME! energy charged by %d (total : %d)\n", charge, p->energy);
        p->graduated = p->credit >= GRADUATE_CREDIT;
    }
}

static void goForward(int player, int steps)
{
    for (int i = 0; i < steps && !players[player].graduated; ++i)
        stepForward(&players[player]);
}

static void actionNode(int player)
{
    Player *p = &players[player];
    const void *node = smmdb_getData(LISTNO_NODE, p->position);
    int energy = smmObj_getEnergy(node);
    char line[MAX_CHARNAME];
    switch (smmObj_getNdType(node)) {
    case SMMNODE_TYPE_LECTURE:
        takeLecture(player, node);
        break;
    case SMMNODE_TYPE_RESTAURANT:
        p->energy += energy;
        printf("   -> Let's eat in %s and charge %d energies (remained energy : %d)\n",
               smmObj_getName(node), energy, p->energy);
        break;
    case SMMNODE_TYPE_LABORATORY:
        if (p->experimentTarget) {
            printf("\n   -> Experiment time! Let's see if you can satisfy professor (threshold: %d)\n",
                   p->experimentTarget);
            p->energy -= energy;
            int result = rolldie(player);
            printf("   -> Experiment result : %d, ", result);
            if (result >= p->experimentTarget) {
                p->experimentTarget = 0;
                printf("success! %s can exit this lab!\n", p->name);
            } else {
                printf("fail T_T. %s needs more experiment......\n", p->name);
            }
        } else {
            puts("   -> This is not experiment time. You can go through this lab.");
        }
        break;
    case SMMNODE_TYPE_GOTOLAB:
        p->position = labIndex;
        p->experimentTarget = rand() % MAX_DIE + 1;
        printf("   -> OMG! This is experiment time!! Player %s goes to the lab.\n", p->name);
        printBoard();
        break;
    case SMMNODE_TYPE_FOODCHANCE: {
        printf("   -> %s gets a food chance! press any key to pick a food card:", p->name);
        readLine(line);
        int index = rand() % smmdb_len(LISTNO_FOODCARD);
        const void *card = smmdb_getData(LISTNO_FOODCARD, index);
        int charge = smmObj_getEnergy(card);
        p->energy += charge;
        printf("   -> %s picks %s and charges %d (remained energy : %d)\n",
               p->name, smmObj_getName(card), charge, p->energy);
        break;
    }
    case SMMNODE_TYPE_FESTIVAL: {
        printf("   -> %s participates to Snow Festival! press any key to pick a festival card:", p->name);
        readLine(line);
        int index = rand() % smmdb_len(LISTNO_FESTCARD);
        const void *card = smmdb_getData(LISTNO_FESTCARD, index);
        printf("   -> MISSION : %s !!\n", smmObj_getName(card));
        printf("   (Press any key when mission is ended.)");
        readLine(line);
        break;
    }
    case SMMNODE_TYPE_HOME:
        break; /* Home was already handled while moving. */
    }
}

int main(void)
{
    atexit(cleanup);
    srand((unsigned)time(NULL));
    if (!loadConfig(BOARDFILEPATH, LISTNO_NODE) ||
        !loadConfig(FOODFILEPATH, LISTNO_FOODCARD) ||
        !loadConfig(FESTFILEPATH, LISTNO_FESTCARD))
        return EXIT_FAILURE;
    if (labIndex < 0) {
        for (int i = 0; i < smmdb_len(LISTNO_NODE); ++i) {
            if (smmObj_getNdType(smmdb_getData(LISTNO_NODE, i)) == SMMNODE_TYPE_GOTOLAB) {
                fputs("[ERROR] Board needs a laboratory for gotoLab.\n", stderr);
                return EXIT_FAILURE;
            }
        }
    }

    printBoard();
    printf("Sookmyung Marble !! Let's Graduate (total credit : %d)!!\n", GRADUATE_CREDIT);
    char line[MAX_CHARNAME];
    long n;
    char *end;
    do {
        printf("Input No. of players (1 ~ %d) :", MAX_PLAYER);
        readLine(line);
        n = strtol(line, &end, 10);
        while (isspace((unsigned char)*end))
            ++end;
    } while (*end || n < 1 || n > MAX_PLAYER);
    generatePlayers((int)n, smmObj_getEnergy(smmdb_getData(LISTNO_NODE, HOME_INDEX)));

    printBoard();
    for (int turn = 0; ; turn = (turn + 1) % playerCount) {
        Player *p = &players[turn];
        printPlayerStatus();
        printf("This is %s's turn ::::", p->name);
        if (!p->experimentTarget) {
            int result = rolldie(turn);
            printf("--> result : %d\n", result);
            goForward(turn, result);
            printBoard();
        }
        if (p->graduated) {
            printf("Congratulations!!!! %s graduates with credits %d (grade:%f)!\n",
                   p->name, p->credit, calcAverageGrade(turn));
            printGrades(turn);
            break;
        }
        actionNode(turn);
    }
    return EXIT_SUCCESS;
}
