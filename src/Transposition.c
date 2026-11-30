#include "../include/Transposition.h"

TranspositionTable TTable;

void InitTT(int mbSize)
{
    // raw byte calculation
    size_t bytes = (size_t)mbSize * 1024 * 1024;
    size_t requestedEntries = bytes / sizeof(TTEntry);

    // align to nearest power of 2. makes indexing cheaper/safer
    TTable.numEntries = 1;
    while (TTable.numEntries <= requestedEntries)
    {
        TTable.numEntries <<= 1;
    }

    TTable.numEntries >>= 1; // overshot, step back

    free(TTable.entries); // free(NULL) is a no-op

    TTable.entries = (TTEntry *)malloc(TTable.numEntries * sizeof(TTEntry));

    if (TTable.entries == NULL)
    {
        printf("Error: Failed to allocate TT!\n");
        exit(1);
    }

    ClearTT();
    // printf("TT initialized with %d entries (%zu MB)\n", TTable.numEntries, (TTable.numEntries * sizeof(TTEntry)) / (1024 * 1024));
}

void ClearTT()
{
    memset(TTable.entries, 0, TTable.numEntries * sizeof(TTEntry));
}

// read tt
// mate scores are stored relative to the node ("mate in N from here") then converts back relative t -root on read
static int ScoreToTT(int score, int ply)
{
    if (score > MATE_BOUND)
        return score + ply;
    if (score < -MATE_BOUND)
        return score - ply;
    return score;
}

static int ScoreFromTT(int score, int ply)
{
    if (score > MATE_BOUND)
        return score - ply;
    if (score < -MATE_BOUND)
        return score + ply;
    return score;
}

int ReadTT(U64 positionKey, int *move, int *score, int alpha, int beta, int depth, int ply)
{
    // map key to index
    size_t index = positionKey & (TTable.numEntries - 1);

    // collision check
    if (TTable.entries[index].hashKey == positionKey)
    {
        *move = TTable.entries[index].move;

        // ignore shallow results
        if (TTable.entries[index].depth >= depth)
        {
            *score = ScoreFromTT(TTable.entries[index].score, ply);
            int flag = TTable.entries[index].flags;

            if (flag == TT_FLAG_EXACT)
            {
                return 1; // exact hit
            }
            if (flag == TT_FLAG_ALPHA && *score <= alpha)
            {
                return 1; // fail-low (upper bound)
            }
            if (flag == TT_FLAG_BETA && *score >= beta)
            {
                return 1; // fail-high (lower bound)
            }
        }
    }
    return 0; // miss
}

// store entry
void WriteTT(U64 positionKey, int move, int score, int depth, int flag, int ply)
{
    size_t index = positionKey & (TTable.numEntries - 1);

    if (TTable.entries[index].hashKey == positionKey && TTable.entries[index].depth > depth)
    {
        return; 
    }

    // a fail-low node has no best move (move == 0). don't let it erase the move an
    // earlier search stored for this same position: that move is still our best
    // ordering guess, and PVS's null-window searches fail low constantly
    if (move == 0 && TTable.entries[index].hashKey == positionKey)
        move = TTable.entries[index].move;

    // replace scheme
    TTable.entries[index].hashKey = positionKey;
    TTable.entries[index].score = ScoreToTT(score, ply);
    TTable.entries[index].flags = flag;
    TTable.entries[index].depth = depth;
    TTable.entries[index].move = move;
}
