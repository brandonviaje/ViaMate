#ifndef MOVEPICKER_H
#define MOVEPICKER_H

#include "Board.h"
#include "MyTypes.h"

// pack a move into 15 bits for the TT: from (6) | to (6) | promotion piece type (3, 0 = none)
static inline int PackMove(Move m)
{
    int promo = (m.flags == FLAG_PROMOTION) ? (m.promotion % 6) : 0;
    return m.from | (m.to << 6) | (promo << 12);
}

int GetPieceIndex(int piece);
int SameMove(Move a, Move b);
int ScoreMove(Move m, Move k1, Move k2, int ttMove);

// score every move once up front, then pick the best remaining one from the precomputed scores
void ScoreMoves(MoveList *list, int *scores, Move k1, Move k2, int ttMove);
void PickNextScoredMove(MoveList *list, int *scores, int moveNum);

#endif
