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
