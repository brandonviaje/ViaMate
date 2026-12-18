#include "../include/MovePicker.h"

// mvv-lva table, attacker vs victim priority for captures
const int mvv_lva[6][6] = {
    {105, 205, 305, 405, 505, 605},
    {104, 204, 304, 404, 504, 604},
    {103, 203, 303, 403, 503, 603},
    {102, 202, 302, 402, 502, 602},
    {101, 201, 301, 401, 501, 601},
    {100, 200, 300, 400, 500, 600}};

int searchHistory[12][64];

// piece values for SEE only (king is "infinite": capturing it ends the exchange)
static const int seeValue[6] = {100, 320, 330, 500, 900, 20000};

// every piece of either colour attacking <sq>, given occupancy <occ> (sliders see through removed pieces)
static U64 AttackersTo(int sq, U64 occ)
{
    U64 bishopsQueens = bitboards[B] | bitboards[b] | bitboards[Q] | bitboards[q];
    U64 rooksQueens = bitboards[R] | bitboards[r] | bitboards[Q] | bitboards[q];

    return (pawnAttacks[BLACK][sq] & bitboards[P]) // white pawns attack sq from where a black pawn on sq would attack
         | (pawnAttacks[WHITE][sq] & bitboards[p])
         | (knightAttacks[sq] & (bitboards[N] | bitboards[n]))
         | (kingAttacks[sq] & (bitboards[K] | bitboards[k]))
         | (GetBishopAttacks(sq, occ) & bishopsQueens)
         | (GetRookAttacks(sq, occ) & rooksQueens);
}

// threshold version of SEE (swap algorithm): instead of computing the exact exchange
// value, keep a running balance and stop as soon as the side to recapture can't change
// the verdict. res flips every capture: 1 = the original mover is winning the exchange.
int SEE(Move m, int threshold)
{
    // castling and promotions: not worth modelling, treat as good
    if (m.flags == FLAG_PROMOTION || m.flags == FLAG_CASTLE_KINGSIDE || m.flags == FLAG_CASTLE_QUEENSIDE)
        return 1;

    int to = m.to;

    // what we win straight away, minus what we need
    int swap = (m.captured == -1 ? 0 : seeValue[m.captured % 6]) - threshold;
    if (swap < 0)
        return 0; // even if nobody recaptures, it's not enough

    // now assume our piece gets taken back
    swap = seeValue[m.piece % 6] - swap;
    if (swap <= 0)
        return 1; // even losing our piece leaves us at/above the threshold

    // the moving piece leaves its square; an en passant victim isn't on <to>, remove it too
    U64 occ = occupied ^ (1ULL << m.from);
    if (m.flags == FLAG_ENPASSANT)
        occ ^= 1ULL << (m.to + (m.piece == P ? -8 : 8));

    U64 bishopsQueens = bitboards[B] | bitboards[b] | bitboards[Q] | bitboards[q];
    U64 rooksQueens = bitboards[R] | bitboards[r] | bitboards[Q] | bitboards[q];

    U64 attackers = AttackersTo(to, occ) & occ;
    int stm = (m.piece < 6) ? WHITE : BLACK;
    int res = 1;

    while (1)
    {
        stm ^= 1;
        attackers &= occ; // drop pieces that have already been used up

        U64 stmAttackers = attackers & (stm == WHITE ? whitePieces : blackPieces);
        if (!stmAttackers)
            break; // side to recapture has nothing left: current verdict stands

        res ^= 1;

        // least valuable attacker
        int pt;
        U64 bb = 0;
        for (pt = 0; pt < 6; pt++)
        {
            bb = stmAttackers & bitboards[stm == WHITE ? pt : pt + 6];
            if (bb)
                break;
        }

        // the king may only recapture if the other side has no attacker left
        if (pt == 5)
            return (attackers & ~stmAttackers) ? res ^ 1 : res;

        swap = seeValue[pt] - swap;
        if (swap < res)
            break;

        // remove that attacker; sliders behind it (x-rays) now see the square
        occ ^= bb & -bb;
        if (pt == 0 || pt == 2 || pt == 4) // pawn, bishop, queen uncover diagonals
            attackers |= GetBishopAttacks(to, occ) & bishopsQueens;
        if (pt == 3 || pt == 4) // rook, queen uncover files/ranks
            attackers |= GetRookAttacks(to, occ) & rooksQueens;
    }

    return res;
}

// normalize piece indices for table lookup
int GetPieceIndex(int piece)
{
    return piece % 6;
}

// check if two moves are the same, used for killers
int SameMove(Move a, Move b)
{
    return (a.from == b.from && a.to == b.to);
}

// score a move for move ordering, accepts killers
int ScoreMove(Move m, Move k1, Move k2, int ttMove)
{
    // if this move is trans Table recommended, search it first
    if (ttMove != 0)
    {
        if (PackMove(m) == ttMove)
            return 30000;
    }

    // captures first, always fire high
    if (m.captured != -1)
    {
        int victim = GetPieceIndex(m.captured);
        int attacker = GetPieceIndex(m.piece);
        return 10000 + mvv_lva[attacker][victim];
    }

    // promotions
    if (m.flags == FLAG_PROMOTION)
        return 9000;

    // killer moves
    if (SameMove(m, k1))
        return 8000;
    if (SameMove(m, k2))
        return 7000;

    // quiet moves: ordered by how often they caused cutoffs elsewhere in the search
    return searchHistory[m.piece][m.to];
}

// score all moves once, scores[i] belongs to list->moves[i]
void ScoreMoves(MoveList *list, int *scores, Move k1, Move k2, int ttMove)
{
    for (int i = 0; i < list->count; i++)
        scores[i] = ScoreMove(list->moves[i], k1, k2, ttMove);
}

// selection step: bring the best remaining move to moveNum, keeping scores in sync
void PickNextScoredMove(MoveList *list, int *scores, int moveNum)
{
    int bestScore = -1;
    int bestIndex = moveNum;

    for (int i = moveNum; i < list->count; i++)
    {
        if (scores[i] > bestScore)
        {
            bestScore = scores[i];
            bestIndex = i;
        }
    }

    if (bestIndex != moveNum)
    {
        Move tempMove = list->moves[moveNum];
        list->moves[moveNum] = list->moves[bestIndex];
        list->moves[bestIndex] = tempMove;

        int tempScore = scores[moveNum];
        scores[moveNum] = scores[bestIndex];
        scores[bestIndex] = tempScore;
    }
}
