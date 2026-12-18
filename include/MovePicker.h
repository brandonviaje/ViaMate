#ifndef MOVEPICKER_H
#define MOVEPICKER_H

#include "Attack.h"
#include "Board.h"
#include "MyTypes.h"

// pack a move into 15 bits for the TT: from (6) | to (6) | promotion piece type (3, 0 = none)
static inline int PackMove(Move m)
{
    int promo = (m.flags == FLAG_PROMOTION) ? (m.promotion % 6) : 0;
    return m.from | (m.to << 6) | (promo << 12);
}

// history heuristic: how often a quiet move [piece][to-square] caused a beta cutoff
#define HISTORY_MAX 6000 // stays below killer scores (7000/8000)
extern int searchHistory[12][64];

// static exchange evaluation: does playing <m> win at least <threshold> centipawns
// once every recapture on the target square is played out (cheapest attacker first)?
int SEE(Move m, int threshold);

int GetPieceIndex(int piece);
int SameMove(Move a, Move b);
int ScoreMove(Move m, Move k1, Move k2, int ttMove);

// score every move once up front, then pick the best remaining one from the precomputed scores
void ScoreMoves(MoveList *list, int *scores, Move k1, Move k2, int ttMove);
void PickNextScoredMove(MoveList *list, int *scores, int moveNum);

#endif
