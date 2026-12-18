// Perft regression suite: verifies move generation against known node counts.
// Positions and counts from https://www.chessprogramming.org/Perft_Results
// Run with: make test

#include "../include/Main.h"

typedef struct
{
    const char *name;
    const char *fen;
    int depth;
    U64 expected;
} PerftCase;

static const PerftCase cases[] = {
    {"startpos", "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1", 5, 4865609ULL},
    {"kiwipete", "r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1", 4, 4085603ULL},
    {"position 3", "8/2p5/3p4/KP5r/1R3p1k/8/4P1P1/8 w - - 0 1", 5, 674624ULL},
    {"position 4", "r3k2r/Pppp1ppp/1b3nbN/nP6/BBP1P3/q4N2/Pp1P2PP/R2Q1RK1 w kq - 0 1", 4, 422333ULL},
    {"position 5", "rnbq1k1r/pp1Pbppp/2p5/8/2B5/8/PPP1NnPP/RNBQK2R w KQ - 1 8", 4, 2103487ULL},
    {"position 6", "r4rk1/1pp1qppp/p1np1n2/2b1p1B1/2B1P1b1/P1NP1N2/1PP1QPPP/R4RK1 w - - 0 10", 4, 3894594ULL},
    // castling through a square attacked by the enemy *king* is illegal (counts from python-chess)
    {"no O-O by K w", "8/8/8/8/8/8/6k1/4K2R w K - 0 1", 4, 2219ULL},
    {"no O-O by K b", "4k2r/6K1/8/8/8/8/8/8 b k - 0 1", 4, 2219ULL},
};

// ---------------------------------------------------------------------------
// State integrity: walk the move tree like perft, but at every node check that
//   1. the incrementally updated Zobrist key matches one computed from scratch
//   2. the occupancy bitboards agree with the 12 piece bitboards
//   3. UndoMove restores the board exactly to what it was before MakeMove
// Perft node counts can't catch these: a wrong hash or a sloppy undo still
// produces the right number of moves, but silently corrupts the TT/repetition.
// ---------------------------------------------------------------------------

typedef struct
{
    U64 bitboards[12];
    U64 whitePieces, blackPieces, occupied;
    U64 positionKey;
    int side, enpassant, halfmove, fullmove, histPly;
    unsigned char castle;
} BoardSnapshot;

static void TakeSnapshot(BoardSnapshot *s)
{
    memcpy(s->bitboards, bitboards, sizeof(s->bitboards));
    s->whitePieces = whitePieces;
    s->blackPieces = blackPieces;
    s->occupied = occupied;
    s->positionKey = positionKey;
    s->side = side;
    s->enpassant = enpassant;
    s->halfmove = halfmove;
    s->fullmove = fullmove;
    s->histPly = histPly;
    s->castle = castle;
}

// returns name of the first field that differs, NULL if identical
static const char *DiffSnapshot(const BoardSnapshot *a, const BoardSnapshot *b)
{
    if (memcmp(a->bitboards, b->bitboards, sizeof(a->bitboards)) != 0)
        return "piece bitboards";
    if (a->whitePieces != b->whitePieces)
        return "whitePieces";
    if (a->blackPieces != b->blackPieces)
        return "blackPieces";
    if (a->occupied != b->occupied)
        return "occupied";
    if (a->positionKey != b->positionKey)
        return "positionKey";
    if (a->side != b->side)
        return "side";
    if (a->enpassant != b->enpassant)
        return "enpassant";
    if (a->castle != b->castle)
        return "castle";
    if (a->halfmove != b->halfmove)
        return "halfmove";
    if (a->fullmove != b->fullmove)
        return "fullmove";
    if (a->histPly != b->histPly)
        return "histPly";
    return NULL;
}

// returns name of the first broken invariant, NULL if the board is consistent
static const char *CheckInvariants(void)
{
    if (positionKey != GeneratePosKey())
        return "positionKey != GeneratePosKey()";

    U64 white = 0, black = 0;
    for (int pc = P; pc <= K; pc++)
        white |= bitboards[pc];
    for (int pc = p; pc <= k; pc++)
        black |= bitboards[pc];

    if (white != whitePieces)
        return "whitePieces out of sync with piece bitboards";
    if (black != blackPieces)
        return "blackPieces out of sync with piece bitboards";
    if ((white | black) != occupied)
        return "occupied out of sync with piece bitboards";
    if (white & black)
        return "a square is occupied by both colours";

    for (int a = 0; a < 12; a++)
        for (int b = a + 1; b < 12; b++)
            if (bitboards[a] & bitboards[b])
                return "two piece types on the same square";

    return NULL;
}

// move sequence from the root to the current node, printed on failure
static Move path[MAX_PLY];

static void PrintPath(int ply)
{
    printf("    after moves:");
    for (int i = 0; i < ply; i++)
    {
        printf(" %c%c%c%c",
               'a' + path[i].from % 8, '1' + path[i].from / 8,
               'a' + path[i].to % 8, '1' + path[i].to / 8);
        if (path[i].flags == FLAG_PROMOTION) // flags are values, not bits
            printf("%c", "pnbrqk"[path[i].promotion % 6]);
    }
    printf("\n");
}

// returns 1 if every node in the tree is consistent, 0 on the first failure
static int VerifyTree(int depth, int ply, U64 *nodes)
{
    const char *err = CheckInvariants();
    if (err)
    {
        printf("    %s\n", err);
        PrintPath(ply);
        return 0;
    }

    if (depth == 0)
    {
        (*nodes)++;
        return 1;
    }

    // GenerateLegalMoves makes/unmakes every pseudo-legal move internally,
    // so it must leave the board exactly as it found it
    BoardSnapshot beforeGen, afterGen;
    TakeSnapshot(&beforeGen);

    MoveList list;
    GenerateLegalMoves(&list);

    TakeSnapshot(&afterGen);
    const char *genDiff = DiffSnapshot(&beforeGen, &afterGen);
    if (genDiff)
    {
        printf("    GenerateLegalMoves changed %s (a make/undo inside it is broken)\n", genDiff);
        PrintPath(ply);
        return 0;
    }

    for (int i = 0; i < list.count; i++)
    {
        BoardSnapshot before, after;
        TakeSnapshot(&before);

        path[ply] = list.moves[i];
        MakeMove(&list.moves[i]);

        if (!VerifyTree(depth - 1, ply + 1, nodes))
            return 0;

        UndoMove(&list.moves[i]);

        TakeSnapshot(&after);
        const char *diff = DiffSnapshot(&before, &after);
        if (diff)
        {
            printf("    UndoMove did not restore %s\n", diff);
            PrintPath(ply + 1);
            return 0;
        }
    }

    return 1;
}

// ---------------------------------------------------------------------------
// SEE (static exchange evaluation). Each case: a capture, and the exact material
// result of playing out all recaptures (values: P100 N320 B330 R500 Q900).
// SEE(m, t) must say yes for t == result and no for t == result + 1.
// ---------------------------------------------------------------------------

typedef struct
{
    const char *name;
    const char *fen;
    const char *move; // e.g. "e2e5"
    int result;
} SeeCase;

static const SeeCase seeCases[] = {
    {"free pawn", "1k1r4/1pp4p/p7/4p3/8/P5P1/1PP4P/2K1R3 w - - 0 1", "e1e5", 100},
    {"PxP, PxP", "4k3/8/3p4/4p3/3P4/8/8/4K3 w - - 0 1", "d4e5", 0},
    {"QxP, PxQ", "4k3/8/3p4/4p3/8/8/8/4QK2 w - - 0 1", "e1e5", -800},
    {"x-ray rooks", "4r1k1/8/8/4p3/8/8/4R3/4RK2 w - - 0 1", "e2e5", 100},
    {"K recaptures", "8/8/3k4/4p3/8/8/4R3/4K3 w - - 0 1", "e2e5", -400},
    {"K can't", "8/8/3k4/4p3/8/8/4R3/4R1K1 w - - 0 1", "e2e5", 100},
    {"en passant", "4k3/8/8/3pP3/8/8/8/4K3 w - d6 0 1", "e5d6", 100},
    {"ep, PxP", "4k3/4p3/8/3pP3/8/8/8/4K3 w - d6 0 1", "e5d6", 0},
    {"NxP, NxN", "1k1r3q/1ppn3p/p4b2/4p3/8/P2N2P1/1PP1R1BP/2K1Q3 w - - 0 1", "d3e5", -220},
};

static int FindMove(const char *uci, Move *out)
{
    int from = (uci[0] - 'a') + (uci[1] - '1') * 8;
    int to = (uci[2] - 'a') + (uci[3] - '1') * 8;

    MoveList list;
    GenerateLegalMoves(&list);
    for (int i = 0; i < list.count; i++)
    {
        if (list.moves[i].from == from && list.moves[i].to == to)
        {
            *out = list.moves[i];
            return 1;
        }
    }
    return 0;
}

static int RunSeeTests(void)
{
    int failures = 0;
    int numSee = sizeof(seeCases) / sizeof(seeCases[0]);

    for (int i = 0; i < numSee; i++)
    {
        ParseFEN((char *)seeCases[i].fen);

        Move m;
        int ok = FindMove(seeCases[i].move, &m);
        int atResult = ok && SEE(m, seeCases[i].result);
        int aboveResult = ok && SEE(m, seeCases[i].result + 1);
        ok = ok && atResult && !aboveResult;

        if (!ok)
            failures++;

        printf("[%s] SEE %-13s %s = %d%s\n", ok ? "PASS" : "FAIL", seeCases[i].name,
               seeCases[i].move, seeCases[i].result,
               ok ? "" : (atResult ? " (said it wins more)" : " (said it wins less)"));
    }
    return failures;
}

int main(void)
{
    InitAttacks();
    InitEvalMasks();
    InitZobrist();
    InitTT(16);

    int numCases = sizeof(cases) / sizeof(cases[0]);
    int failures = 0;

    // state integrity first: it pinpoints the broken make/undo, whereas a
    // corrupted board can crash plain perft before it reports anything
    // (one ply shallower since every node recomputes the hash)
    for (int i = 0; i < numCases; i++)
    {
        ParseFEN((char *)cases[i].fen);
        int depth = cases[i].depth - 1;

        long long start = GetTimeMs();
        U64 nodes = 0;
        int ok = VerifyTree(depth, 0, &nodes);
        long long elapsed = GetTimeMs() - start;

        if (!ok)
            failures++;

        printf("[%s] %-13s hash+undo depth %d: %llu nodes checked %lldms\n",
               ok ? "PASS" : "FAIL", cases[i].name, depth, nodes, elapsed);
    }

    printf("\n");
    for (int i = 0; i < numCases; i++)
    {
        ParseFEN((char *)cases[i].fen);

        long long start = GetTimeMs();
        U64 nodes = Perft(cases[i].depth);
        long long elapsed = GetTimeMs() - start;

        int ok = (nodes == cases[i].expected);
        if (!ok)
            failures++;

        printf("[%s] %-13s depth %d: %llu (expected %llu) %lldms\n",
               ok ? "PASS" : "FAIL", cases[i].name, cases[i].depth,
               nodes, cases[i].expected, elapsed);
    }

    printf("\n");
    failures += RunSeeTests();

    int total = numCases * 2 + (int)(sizeof(seeCases) / sizeof(seeCases[0]));
    printf("\n%d/%d passed\n", total - failures, total);

    // non-zero exit code makes `make test` (and CI) fail
    return failures ? 1 : 0;
}
