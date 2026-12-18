#include "../include/Search.h"

S_SEARCHINFO info;
Move killerMoves[MAX_PLY][2];
Move pvTable[MAX_PLY][MAX_PLY];
int pvLength[MAX_PLY];

// get time in milliseconds from linux
long long GetTimeMs()
{
    struct timeval t;
    gettimeofday(&t, NULL);
    return (long long)t.tv_sec * 1000 + t.tv_usec / 1000;
}

// checks if we ran out of time check every 2048 nodes to not slow things down
void CheckTime()
{
    if (info.nodes % 2048 == 0)
    {
        if (GetTimeMs() > info.stopTime)
        {
            info.stopped = 1;
        }
    }
}

void ClearSearch()
{
    static int lmrReady = 0;
    if (!lmrReady)
    {
        InitLMR();
        lmrReady = 1;
    }

    info.nodes = 0;
    info.stopped = 0;
    info.startTime = GetTimeMs();
    memset(killerMoves, 0, sizeof(killerMoves));
    memset(searchHistory, 0, sizeof(searchHistory));
}

// single repeat is scored as a draw inside the search (standard practice)
int IsRepetition()
{
    int start = histPly - halfmove;
    if (start < 0)
        start = 0;

    // same side to move only appears every 2 plies
    for (int i = histPly - 2; i >= start; i -= 2)
    {
        if (history[i] == positionKey)
            return 1;
    }
    return 0;
}

// late move reduction table: reduction grows with depth and with how late the move comes
int lmrTable[MAX_PLY][MAX_MOVES];

void InitLMR()
{
    for (int d = 1; d < MAX_PLY; d++)
        for (int m = 1; m < MAX_MOVES; m++)
            lmrTable[d][m] = (int)(0.75 + log(d) * log(m) / 2.25);
}

// reward a quiet move that caused a cutoff; deeper cutoffs are worth more.
// when any entry gets too big, halve the whole table so old information fades
void UpdateHistory(Move m, int depth)
{
    searchHistory[m.piece][m.to] += depth * depth;

    if (searchHistory[m.piece][m.to] > HISTORY_MAX)
    {
        for (int pc = 0; pc < 12; pc++)
            for (int sq = 0; sq < 64; sq++)
                searchHistory[pc][sq] /= 2;
    }
}

// does <color> have any piece besides pawns and king? (null move is unsafe without one: zugzwang)
int HasNonPawnMaterial(int color)
{
    if (color == WHITE)
        return (bitboards[N] | bitboards[B] | bitboards[R] | bitboards[Q]) != 0;
    return (bitboards[n] | bitboards[b] | bitboards[r] | bitboards[q]) != 0;
}

// alpha beta search algorithm
int AlphaBeta(int alpha, int beta, int depth, int ply, int doNull)
{
    // if we go too deep, just stop and evaluate
    if (ply >= MAX_PLY)
        return Evaluate();

    // check clock periodically
    if ((info.nodes & 2047) == 0)
        CheckTime();

    // abort if time is up
    if (info.stopped)
        return 0;

    // draw by repetition or 50-move rule 
    if (halfmove >= 100 || IsRepetition())
        return 0;

    // check the transposition table if we've seen this exact position before, use that score
    int score = -INF;
    int ttMovePacked = 0;
    int ttScore = -INF;

    if (ReadTT(positionKey, &ttMovePacked, &ttScore, alpha, beta, depth, ply))
    {
        return ttScore;
    }

    // if we hit depth 0, run quiescence search
    if (depth <= 0)
        return Quiescence(alpha, beta, ply);

    info.nodes++;

    int inCheck = IsKingInCheck(side);
    int pvNode = (beta - alpha) > 1; // null-window nodes (from PVS) are not PV nodes

    // check extension: positions in check are forcing and often tactical, so search one ply deeper
    if (inCheck)
        depth++;

    // static eval of this node, used by the pruning below (meaningless when in check)
    int staticEval = inCheck ? -INF : Evaluate();

    // reverse futility pruning: near the leaves, if we're already ahead of beta by more
    // than any reasonable swing the remaining depth could produce, assume the opponent
    // won't allow this position and cut off without searching.
    // not in PV nodes (we need exact scores there) and not near mate scores.
    if (!pvNode && !inCheck && depth <= RFP_MAX_DEPTH && beta < MATE_BOUND &&
        staticEval - RFP_MARGIN * depth >= beta)
        return beta;

    // null move pruning: if we're so far ahead that even passing the turn keeps us >= beta,
    // a real move will too, so cut off with a much shallower search.
    // not when in check (passing would be illegal), not in pawn endgames (zugzwang),
    // and never twice in a row.
    if (doNull && !inCheck && !pvNode && depth >= 3 && HasNonPawnMaterial(side) && staticEval >= beta)
    {
        int R = 3 + depth / 6; // reduction

        NullMoveUndo undo;
        MakeNullMove(&undo);
        int nullScore = -AlphaBeta(-beta, -beta + 1, depth - 1 - R, ply + 1, 0);
        UndoNullMove(&undo);

        if (info.stopped)
            return 0;

        if (nullScore >= beta)
            return beta; // fail-hard; also avoids returning an unproven mate score
    }

    // pseudo-legal moves: legality is checked after MakeMove below
    MoveList list;
    GenerateMoves(&list);

    int legalMoves = 0;
    int alphaOrig = alpha;
    Move bestMove = {0};

    // grab killer moves for sorting later
    Move k1 = killerMoves[ply][0];
    Move k2 = killerMoves[ply][1];

    int scores[MAX_MOVES];
    ScoreMoves(&list, scores, k1, k2, ttMovePacked);

    // loop through all moves
    for (int i = 0; i < list.count; i++)
    {
        // pick best-looking move next
        PickNextScoredMove(&list, scores, i);

        Move m = list.moves[i];

        MakeMove(&list.moves[i]);

        // check for legality
        if (IsKingInCheck(side ^ 1))
        {
            UndoMove(&list.moves[i]);
            continue;
        }

        legalMoves++;

        // principal variation search: assume the first move (best by ordering) is best,
        // and just *prove* the others are worse with a cheap null window (alpha, alpha+1)
        if (legalMoves == 1)
        {
            score = -AlphaBeta(-beta, -alpha, depth - 1, ply + 1, 1);
        }
        else
        {
            // late move reductions: quiet moves late in the ordering are probably bad,
            // so search them shallower first and only search full depth if they surprise us
            int reduction = 0;
            int quiet = (m.captured == -1 && m.flags != FLAG_PROMOTION);
            int givesCheck = IsKingInCheck(side); // side to move is now the opponent

            if (depth >= 3 && legalMoves > 3 && quiet && !inCheck && !givesCheck &&
                !SameMove(m, k1) && !SameMove(m, k2))
            {
                reduction = lmrTable[depth < MAX_PLY ? depth : MAX_PLY - 1][legalMoves < MAX_MOVES ? legalMoves : MAX_MOVES - 1];
                if (pvNode)
                    reduction--; // be more careful along the principal variation
                if (reduction > depth - 2)
                    reduction = depth - 2; // always leave at least depth 1
                if (reduction < 0)
                    reduction = 0;
            }

            score = -AlphaBeta(-alpha - 1, -alpha, depth - 1 - reduction, ply + 1, 1);

            // reduced search beat alpha: verify at full depth (still null window)
            if (reduction > 0 && score > alpha)
                score = -AlphaBeta(-alpha - 1, -alpha, depth - 1, ply + 1, 1);

            // it beat alpha after all: re-search with the full window to get its real score
            if (score > alpha && score < beta)
                score = -AlphaBeta(-beta, -alpha, depth - 1, ply + 1, 1);
        }

        UndoMove(&list.moves[i]);

        if (info.stopped)
            return 0;

        // if this move is too good, the opponent won't let us play it (beta cutoff)
        if (score >= beta)
        {
            // if it wasn't a capture, remember it as a "killer" move and reward it in history
            if (m.captured == -1)
            {
                if (!SameMove(m, killerMoves[ply][0]))
                {
                    killerMoves[ply][1] = killerMoves[ply][0];
                    killerMoves[ply][0] = m;
                }
                UpdateHistory(m, depth);
            }

            // save to transp table (lower bound)
            WriteTT(positionKey, PackMove(m), beta, depth, TT_FLAG_BETA, ply);

            return beta;
        }

        // if we found a new best move, update alpha
        if (score > alpha)
        {
            alpha = score;
            bestMove = m;
        }
    }

    // checkmate or stalemate
    if (legalMoves == 0)
    {
        if (inCheck)
            return -MATE + ply; // checkmate
        else
            return 0; // stalemate
    }

    // save result to transp table
    int packedBest = PackMove(bestMove);

    if (alpha > alphaOrig)
    {
        WriteTT(positionKey, packedBest, alpha, depth, TT_FLAG_EXACT, ply);
    }
    else
    {
        WriteTT(positionKey, packedBest, alpha, depth, TT_FLAG_ALPHA, ply);
    }

    return alpha;
}

// UCI score: "cp X" normally, "mate N" (N in moves, negative = getting mated) for mate scores
void PrintScore(int score)
{
    if (score > MATE_BOUND)
        printf("score mate %d", (MATE - score + 1) / 2);
    else if (score < -MATE_BOUND)
        printf("score mate %d", -(MATE + score) / 2);
    else
        printf("score cp %d", score);
}

// search every root move at <depth> inside the window (alpha, beta).
// returns the best score and writes the best move to *outMove.
// a score <= alpha (fail low) or >= beta (fail high) is only a bound, not the real score.
static int SearchRoot(int depth, int alpha, int beta, int prevBestPacked, Move *outMove)
{
    MoveList list;
    GenerateMoves(&list); // pseudo-legal, illegal moves are skipped after MakeMove

    Move bestMove = {0};
    int bestScore = -INF;

    // search the previous iteration's best move first
    int scores[MAX_MOVES];
    ScoreMoves(&list, scores, (Move){0}, (Move){0}, prevBestPacked);

    for (int i = 0; i < list.count; i++)
    {
        PickNextScoredMove(&list, scores, i);

        MakeMove(&list.moves[i]);

        if (IsKingInCheck(side ^ 1))
        {
            UndoMove(&list.moves[i]);
            continue;
        }

        // PVS: full window for the first legal move, null window after
        int score;
        if (bestScore == -INF)
        {
            score = -AlphaBeta(-beta, -alpha, depth - 1, 1, 1);
        }
        else
        {
            score = -AlphaBeta(-alpha - 1, -alpha, depth - 1, 1, 1);
            if (score > alpha && score < beta)
                score = -AlphaBeta(-beta, -alpha, depth - 1, 1, 1);
        }

        UndoMove(&list.moves[i]);

        if (info.stopped)
            break;

        if (score > bestScore)
        {
            bestScore = score;
            bestMove = list.moves[i];
        }

        if (score > alpha)
            alpha = score;

        // fail high: the caller will widen the window and search again
        if (score >= beta)
            break;
    }

    *outMove = bestMove;
    return bestScore;
}

// handle search process, start at depth 1 and goes deeper until time runs out
void SearchPosition(int maxDepth, int timeAllocatedMs)
{
    ClearSearch();
    info.stopTime = info.startTime + timeAllocatedMs;

    Move bestMove = {0};
    int bestScore = 0;

    // loop from depth 1 up to maxDepth
    for (int currentDepth = 1; currentDepth <= maxDepth; currentDepth++)
    {
        if (GetTimeMs() >= info.stopTime)
            break;

        int prevBestPacked = (currentDepth > 1) ? PackMove(bestMove) : 0;

        // aspiration windows: the score rarely moves much between iterations, so search
        // a narrow window around the last score (narrow windows cut off far more).
        // if the real score falls outside it, widen that side and search again.
        int window = ASP_WINDOW;
        int alpha = -INF;
        int beta = INF;
        if (currentDepth >= ASP_MIN_DEPTH && bestScore > -MATE_BOUND && bestScore < MATE_BOUND)
        {
            alpha = bestScore - window;
            beta = bestScore + window;
        }

        Move depthBestMove = {0};
        int depthBestScore;

        while (1)
        {
            depthBestScore = SearchRoot(currentDepth, alpha, beta, prevBestPacked, &depthBestMove);

            if (info.stopped)
                break;

            window *= 2;

            if (depthBestScore <= alpha && alpha > -INF)
            {
                // fail low: the position is worse than we thought, lower alpha
                alpha = (depthBestScore - window > -INF) ? depthBestScore - window : -INF;
            }
            else if (depthBestScore >= beta && beta < INF)
            {
                // fail high: better than we thought, raise beta, and try this move first
                beta = (depthBestScore + window < INF) ? depthBestScore + window : INF;
                prevBestPacked = PackMove(depthBestMove);
            }
            else
            {
                break; // score is inside the window: exact
            }

            // after a few misses just open the window fully
            if (window > ASP_MAX_WINDOW)
            {
                alpha = -INF;
                beta = INF;
            }
        }

        if (info.stopped)
            break;

        bestMove = depthBestMove;
        bestScore = depthBestScore;

        // print info for the gui
        long timeSpent = GetTimeMs() - info.startTime;
        if (timeSpent == 0)
            timeSpent = 1;

        printf("info depth %d ", currentDepth);
        PrintScore(bestScore);
        printf(" nodes %ld time %ld nps %ld pv", info.nodes, timeSpent, (info.nodes * 1000) / timeSpent);

        // print the best move found so far
        char f1 = 'a' + (bestMove.from % 8);
        char r1 = '1' + (bestMove.from / 8);
        char f2 = 'a' + (bestMove.to % 8);
        char r2 = '1' + (bestMove.to / 8);
        printf(" %c%c%c%c", f1, r1, f2, r2);

        if (bestMove.flags == FLAG_PROMOTION)
            printf("%c", GetPromotionChar(bestMove.promotion));

        printf("\n");
    }

    // tell the gui our final decision
    char f1 = 'a' + (bestMove.from % 8);
    char r1 = '1' + (bestMove.from / 8);
    char f2 = 'a' + (bestMove.to % 8);
    char r2 = '1' + (bestMove.to / 8);
    printf("bestmove %c%c%c%c", f1, r1, f2, r2);

    if (bestMove.flags == FLAG_PROMOTION)
        printf("%c", GetPromotionChar(bestMove.promotion));

    printf("\n");
}

// quiescence search (resolve noisy moves)
int Quiescence(int alpha, int beta, int ply)
{
    if (ply >= MAX_PLY)
        return Evaluate();

    if ((info.nodes & 2047) == 0)
        CheckTime();

    if (info.stopped)
        return 0;

    info.nodes++;

    // search every evasion
    int inCheck = IsKingInCheck(side);

    if (!inCheck)
    {
        // assume u don't have to capture back if already winning
        int score = Evaluate();

        if (score >= beta)
            return beta;
        if (score > alpha)
            alpha = score;
    }

    MoveList list;
    GenerateMoves(&list); // pseudo-legal, illegal moves are skipped after MakeMove
    int legalMoves = 0;

    // no killer moves or TT move needed here
    int scores[MAX_MOVES];
    ScoreMoves(&list, scores, (Move){0}, (Move){0}, 0);

    for (int i = 0; i < list.count; i++)
    {
        PickNextScoredMove(&list, scores, i);
        Move m = list.moves[i];

        // ignore quiet moves, only check captures and promotions (unless escaping check)
        if (!inCheck && m.captured == -1 && m.flags != FLAG_PROMOTION)
            continue;

        // skip captures that lose material once all recaptures are played out (e.g. QxP defended by a pawn)
        if (!inCheck && !SEE(m, 0))
            continue;

        MakeMove(&list.moves[i]);

        if (IsKingInCheck(side ^ 1))
        {
            UndoMove(&list.moves[i]);
            continue;
        }

        legalMoves++;
        int tempScore = -Quiescence(-beta, -alpha, ply + 1);

        UndoMove(&list.moves[i]);

        if (info.stopped)
            return 0;

        if (tempScore >= beta)
            return beta;
        if (tempScore > alpha)
            alpha = tempScore;
    }

    // in check with no legal move: checkmate
    if (inCheck && legalMoves == 0)
        return -MATE + ply;

    return alpha;
}



void RunBenchmark()
{
    printf("--- Starting Search Optimization Benchmark ---\n");
    
    // kiwipete position
    char fen[] = "r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1";
    
    ParseFEN(fen); 

    int testDepth = 7;
    printf("Searching Kiwipete to Depth %d...\n", testDepth);
    
    // run search with a massive time limit so it goes to depth 7
    SearchPosition(testDepth, 9999999); 

    // calculate effective branching factor (Nodes ^ (1 / Depth))
    double ebf = pow((double)info.nodes, 1.0 / testDepth);

    printf("\n--- Benchmark Results ---\n");
    printf("Total Nodes Searched: %ld\n", info.nodes);
    printf("Effective Branching Factor: %.2f\n", ebf);
    printf("-------------------------\n");
}
