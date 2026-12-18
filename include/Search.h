#ifndef SEARCH_H
#define SEARCH_H

#include "Board.h"
#include "Evaluate.h"
#include "MoveGen.h"
#include "MovePicker.h"
#include "MyTypes.h"
#include <sys/time.h>
#include "Transposition.h"
#include "Utils.h"
#include <math.h> 

typedef struct
{
    long nodes;
    long long startTime;
    long long stopTime;
    int depth;
    int stopped;
} S_SEARCHINFO;

// reverse futility pruning: max remaining depth, and eval margin per ply of depth (centipawns)
#define RFP_MAX_DEPTH 6
#define RFP_MARGIN 80

// aspiration windows: first iteration that uses one, starting half-width, and the
// width after which we give up and search the full window (centipawns)
#define ASP_MIN_DEPTH 4
#define ASP_WINDOW 25
#define ASP_MAX_WINDOW 500

extern S_SEARCHINFO info;
long long GetTimeMs();
void CheckTime();
void ClearSearch();
int IsRepetition();
int HasNonPawnMaterial(int color);
void InitLMR();
void UpdateHistory(Move m, int depth);
int AlphaBeta(int alpha, int beta, int depth, int ply, int doNull);
void PrintScore(int score);
void SearchPosition(int maxDepth, int timeAllocatedMs);
int Quiescence(int alpha, int beta, int ply);
char GetPromotionChar(int promotedPiece);
void RunBenchmark();

#endif
