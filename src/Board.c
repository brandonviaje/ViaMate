#include "../include/Board.h"

// Bitboards
U64 bitboards[12];
U64 whitePieces;
U64 blackPieces;
U64 occupied;

// Game states
int side; // 0 = white, 1 = black
int enpassant;
int castlePerm;
unsigned char castle;
int halfmove;
int fullmove;
U64 history[MAX_GAME_PLY];
int histPly;

void UpdateBitboards()
{
    whitePieces = 0ULL;
    blackPieces = 0ULL;
    occupied = 0ULL;

    // Combine all white pieces
    for (int i = P; i <= K; i++)
    {
        whitePieces |= bitboards[i];
    }

    // Combine all black pieces
    for (int i = p; i <= k; i++)
    {
        blackPieces |= bitboards[i];
    }

    occupied = whitePieces | blackPieces;
}

void ResetBoardState()
{
    // Reset game state variables
    side = -1;
    enpassant = -1;
    castle = 0;
    halfmove = 0;
    fullmove = 0;
    positionKey = 0;
    histPly = 0;

    // Initialize bitboards for each chess piece
    for (int i = 0; i < 12; i++)
    {
        bitboards[i] = 0uLL;
    }

    // Initialize misc. bitboards to 0s
    whitePieces = 0uLL;
    blackPieces = 0uLL;
    occupied = 0uLL;
}

int CharToPiece(char c)
{
    switch (c)
    {
    case 'P':
        return P;
    case 'N':
        return N;
    case 'B':
        return B;
    case 'R':
        return R;
    case 'Q':
        return Q;
    case 'K':
        return K;
    case 'p':
        return p;
    case 'n':
        return n;
    case 'b':
        return b;
    case 'r':
        return r;
    case 'q':
        return q;
    case 'k':
        return k;
    default:
        return -1;
    }
}

// Set Piece on square
void SetPiece(int piece, int square)
{
    SetBit(bitboards[piece], square);

    if (piece <= K)
        SetBit(whitePieces, square);
    else
        SetBit(blackPieces, square);

    SetBit(occupied, square);
}

void PrintBitBoard(U64 board)
{
    // Print ranks from 8 to 1
    for (int rank = 7; rank >= 0; rank--)
    {
        printf("%d  ", rank + 1); // Rank label on the left
        for (int file = 0; file < 8; file++)
        {
            int square = rank * 8 + file;
            printf(" %c", GetBit(board, square) ? '1' : '.');
        }
        printf("\n");
    }
    printf("\n    a b c d e f g h\n");
}

// Parse FEN String to capture the current game state
void ParseFEN(char *FEN)
{
    // Parse FEN into 6 fields
    char *fields[6];
    int i = 0;
    char *fen_copy = strdup(FEN);
    char *token = strtok(fen_copy, " ");

    while (token != NULL && i < 6)
    {
        fields[i++] = token;
        token = strtok(NULL, " ");
    }

    // Catch invalid FEN notation
    if (i < 6)
    {
        fprintf(stderr, "%s", "Error: Invalid FEN (missing fields)\n");
        free(fen_copy);
        exit(EXIT_FAILURE);
    }

    // Reset bitboards and game states
    ResetBoardState();

    // Initialize Board Layout
    int rank = 7;
    int file = 0;

    for (int i = 0; i < strlen(fields[0]); i++)
    {
        // Check if you reach a delimiter
        if (fields[0][i] == '/')
        {
            rank--;
            file = 0;
            continue;
        }

        // If you get an int n skip n squares
        if (isdigit(fields[0][i]))
        {
            file += fields[0][i] - '0';
            continue;
        }

        // Update corresponding bitboard
        int piece = CharToPiece(fields[0][i]);

        if (piece == -1)
        {
            fprintf(stderr, "Error: Invalid FEN Notation!\n");
            exit(EXIT_FAILURE);
        }

        // Calculate square index of the bitboard
        int square = rank * 8 + file;
        SetPiece(piece, square);

        file++; // increment file
    }

    side = (fields[1][0] == 'w') ? WHITE : BLACK; // Current side

    // Castling rights
    for (int j = 0; j < strlen(fields[2]); j++)
    {
        // determine current castling rights
        switch (fields[2][j])
        {
        case 'K':
            castle |= WHITE_CASTLE_K;
            break;
        case 'Q':
            castle |= WHITE_CASTLE_Q;
            break;
        case 'k':
            castle |= BLACK_CASTLE_K;
            break;
        case 'q':
            castle |= BLACK_CASTLE_Q;
            break;
        }
    }

    // En passant
    if (fields[3][0] == '-')
        enpassant = -1;
    else
    {
        int file_ep = fields[3][0] - 'a';
        int rank_ep = fields[3][1] - '1';
        enpassant = rank_ep * 8 + file_ep;
    }

    halfmove = atoi(fields[4]); // Halfmove clock
    fullmove = atoi(fields[5]); // Fullmove number
    free(fen_copy);             // dealloc memory
    UpdateBitboards();
    positionKey = GeneratePosKey(); // compute the initial key from scratch
}

// make move
void MakeMove(Move *move)
{
    int piece = move->piece;
    int from = move->from;
    int to = move->to;
    int captured = move->captured;
    int promotedPiece = move->promotion;
    int moveFlag = move->flags;

    // Save state for undo
    move->prevCastle = castle;
    move->prevEnpassant = enpassant;
    move->prevHalfMove = halfmove;
    history[histPly++] = positionKey; // remember position before this move

    HashSide();             // flip side in hash
    HashCastle();           // remove old castling rights
    HashPiece(piece, from); // remove moving piece from source

    if (enpassant != -1)
        HashEnPassant();
    if (captured != -1 && moveFlag != FLAG_ENPASSANT)
        HashPiece(captured, to);

    // Create bit mask of from and to square
    U64 fromMask = 1ULL << from;
    U64 toMask = 1ULL << to;
    enpassant = -1;

    switch (moveFlag)
    {
    case FLAG_CASTLE_KINGSIDE:
    {
        MovePiece(piece, fromMask, toMask); // move piecec from -> to
        HashPiece(piece, to);               // hash: Add King to new square
        U64 fromRook, toRook;               // mask for a specific rooks position, mask to place the rook at that position

        // kingside castle white
        if (side == WHITE)
        {
            fromRook = 1ULL << 7;           // h1 rook
            toRook = 1ULL << (to - 1);      // f1
            MovePiece(R, fromRook, toRook); // move rook from -> to
            HashPiece(R, 7);                // hash rook move
            HashPiece(R, 5);                // hash Rook move
        }
        else
        {                                   // kingside castle black
            fromRook = 1ULL << 63;          // h8 rook
            toRook = 1ULL << (to - 1);      // f8
            MovePiece(r, fromRook, toRook); // move rook from -> to
            HashPiece(r, 63);               // hash Rook Move
            HashPiece(r, 61);               // hash Rook Move
        }
        break;
    }
    case FLAG_CASTLE_QUEENSIDE:
    {
        MovePiece(piece, fromMask, toMask);
        HashPiece(piece, to); // hash: Add King
        U64 fromRook, toRook; // mask for a from position and to position for rooks

        // Update corresponding bitboards
        if (side == WHITE)
        {
            fromRook = 1ULL << 0;           // a1 rook
            toRook = 1ULL << (to + 1);      // d1
            MovePiece(R, fromRook, toRook); // move rook from -> to
            HashPiece(R, 0);                // hash Rook Move
            HashPiece(R, 3);                // hash Rook Move
        }
        else
        {
            fromRook = 1ULL << 56;          // a8 rook
            toRook = 1ULL << (to + 1);      // d8
            MovePiece(r, fromRook, toRook); // move rook from -> to
            HashPiece(r, 56);               // hash Rook Move
            HashPiece(r, 59);               // hash Rook Move
        }
        break;
    }
    case FLAG_DOUBLE_PUSH:
    {
        MovePiece(piece, fromMask, toMask);
        HashPiece(piece, to);                        // hash: Add Pawn
        enpassant = side == WHITE ? to - 8 : to + 8; // set enpassant square
        HashEnPassant();                             // add new enpassant square to hash
        break;
    }
    case FLAG_ENPASSANT:
    {
        MovePiece(piece, fromMask, toMask);
        HashPiece(piece, to); // add Pawn to dest

        // remove captured piece from its bitboard: behind the pawn that just moved
        int capturedSquare = side == WHITE ? to - 8 : to + 8;
        U64 capturedMask = 1ULL << capturedSquare;
        int capPawn = (side == WHITE) ? p : P;
        bitboards[capPawn] &= ~capturedMask;

        // Update corresponding bitboards
        if (side == WHITE)
            blackPieces &= ~capturedMask;
        else
            whitePieces &= ~capturedMask;

        occupied &= ~capturedMask;
        HashPiece(capPawn, capturedSquare); // remove captured EP pawn
        break;
    }
    case FLAG_PROMOTION:
    {
        // Check if the move made is a capture
        if (captured != -1)
        {
            // remove captured piece from its bitboard
            bitboards[captured] &= ~toMask;

            // Update corresponding captured pieces bitboard
            if (captured <= K)
            {
                whitePieces &= ~toMask;
            }
            else
            {
                blackPieces &= ~toMask;
            }
            occupied &= ~toMask;
        }
        // remove pawn from from-square
        bitboards[piece] &= ~fromMask;
        occupied &= ~fromMask;

        if (piece <= K)
            whitePieces &= ~fromMask;
        else
            blackPieces &= ~fromMask;

        RestorePiece(promotedPiece, toMask); // place promoted piece
        HashPiece(promotedPiece, to);        // add promoted piece
        break;
    }
    default:
    {
        // check if move made is a capture
        if (captured != -1)
        {
            // remove captured piece from its bitboard
            bitboards[captured] &= ~toMask;

            // Update corresponding captured pieces bitboard
            if (captured <= K)
            {
                whitePieces &= ~toMask;
            }
            else
            {
                blackPieces &= ~toMask;
            }
            occupied &= ~toMask;
        }
        MovePiece(piece, fromMask, toMask);
        HashPiece(piece, to); // add piece to new square
        break;
    }
    }
    UpdateCastlingRights(piece, from, to, captured);
    HashCastle(); // add new castling rights

    // update halfmove and full move clock
    if (piece == P || piece == p || captured != -1)
        halfmove = 0;
    else
        halfmove++;

    if (side == BLACK) // fullmove update after black moves
        fullmove++;

    side ^= 1; // flip sides
}

// Undo Move Function
void UndoMove(Move *move)
{
    int piece = move->piece;
    int from = move->from;
    int to = move->to;
    int captured = move->captured;
    int promotedPiece = move->promotion;
    int moveFlag = move->flags;

    // get prev side
    int prevSide = side ^ 1;

    //  hash reversal
    HashSide();
    HashCastle();
    if (enpassant != -1)
        HashEnPassant();

    // bitmasks of from and to squares
    U64 fromMask = 1ULL << from;
    U64 toMask = 1ULL << to;
    enpassant = move->prevEnpassant;
    castle = move->prevCastle;

    //  restore old right ands enpassant
    HashCastle();
    if (enpassant != -1)
        HashEnPassant();

    switch (moveFlag)
    {
    case FLAG_CASTLE_KINGSIDE:
    {
        MovePiece(piece, toMask, fromMask); // move king back
        U64 fromRook, toRook;
        HashPiece(piece, to);   // Remove K from to
        HashPiece(piece, from); // Add K to from

        if (prevSide == WHITE)
        {                              // undoing White's move
            fromRook = 1ULL << 7;      // h1 rook
            toRook = 1ULL << (to - 1); // f1
            MovePiece(R, toRook, fromRook);
            HashPiece(R, 5); // reverse Rook
            HashPiece(R, 7);
        }
        else
        {                              // undoing Black's move
            fromRook = 1ULL << 63;     // h8 rook
            toRook = 1ULL << (to - 1); // f8
            MovePiece(r, toRook, fromRook);
            HashPiece(r, 61); // reverse Rook
            HashPiece(r, 63);
        }
        break;
    }
    case FLAG_CASTLE_QUEENSIDE:
    {
        MovePiece(piece, toMask, fromMask); // Move king back
        HashPiece(piece, to);
        HashPiece(piece, from);
        U64 fromRook, toRook;

        if (prevSide == WHITE)
        {                              // undoing White's move
            fromRook = 1ULL << 0;      // a1 rook
            toRook = 1ULL << (to + 1); // d1
            MovePiece(R, toRook, fromRook);
            HashPiece(R, 3);
            HashPiece(R, 0);
        }
        else
        {                              // undoing Black's move
            fromRook = 1ULL << 56;     // a8 rook
            toRook = 1ULL << (to + 1); // d8
            MovePiece(r, toRook, fromRook);
            HashPiece(r, 59);
            HashPiece(r, 56);
        }
        break;
    }
    case FLAG_DOUBLE_PUSH:
    {
        MovePiece(piece, toMask, fromMask); // move piece back
        HashPiece(piece, to);
        HashPiece(piece, from);
        break;
    }
    case FLAG_ENPASSANT:
    {
        MovePiece(piece, toMask, fromMask);
        HashPiece(piece, to);
        HashPiece(piece, from);                                   // Move pawn back
        int capturedSquare = prevSide == WHITE ? to - 8 : to + 8; // get captured square
        U64 capturedMask = 1ULL << capturedSquare;
        int capPawn = (prevSide == WHITE) ? p : P;
        RestorePiece(capPawn, capturedMask);
        HashPiece(capPawn, capturedSquare); // restore captured pawn
        break;
    }
    case FLAG_PROMOTION:
    {
        bitboards[promotedPiece] &= ~toMask; // remove promoted piece
        occupied &= ~toMask;

        if (promotedPiece <= K)
            whitePieces &= ~toMask;
        else
            blackPieces &= ~toMask;

        HashPiece(promotedPiece, to);  // remove promoted
        RestorePiece(piece, fromMask); // restore pawn
        HashPiece(piece, from);        // add pawn

        if (captured != -1)
        {
            RestorePiece(captured, toMask);
            HashPiece(captured, to); // add captured
        }
        break;
    }
    default:
    {
        MovePiece(piece, toMask, fromMask);
        HashPiece(piece, to);
        HashPiece(piece, from); // move piece back
        if (captured != -1)
        {
            RestorePiece(captured, toMask);
            HashPiece(captured, to); // restore captured
        }
        break;
    }
    }
    side ^= 1; // flip side

    // restore half and full moves
    halfmove = move->prevHalfMove;
    histPly--;
    if (side == BLACK) // we just undid Black's move
        fullmove--;
}

// pass the turn without moving: flip side, clear en passant
void MakeNullMove(NullMoveUndo *undo)
{
    undo->positionKey = positionKey;
    undo->enpassant = enpassant;
    undo->halfmove = halfmove;

    history[histPly++] = positionKey;

    if (enpassant != -1)
        HashEnPassant(); // remove the en passant square from the hash
    enpassant = -1;

    // a null move isn't a real move: don't let repetition detection look back through it
    halfmove = 0;

    side ^= 1;
    HashSide();
}

void UndoNullMove(NullMoveUndo *undo)
{
    side ^= 1;
    enpassant = undo->enpassant;
    halfmove = undo->halfmove;
    positionKey = undo->positionKey;
    histPly--;
}

// Move a piece from one square to another
void MovePiece(int piece, U64 fromMask, U64 toMask)
{
    bitboards[piece] &= ~fromMask; // clear piece from old square
    bitboards[piece] |= toMask;    // set to new square

    // set corresponding bitboards
    if (piece <= K)
    { // white piece
        whitePieces &= ~fromMask;
        whitePieces |= toMask;
    }
    else
    { // black piece
        blackPieces &= ~fromMask;
        blackPieces |= toMask;
    }

    occupied &= ~fromMask;
    occupied |= toMask;
}

// restore a piece to a square
void RestorePiece(int piece, U64 mask)
{
    bitboards[piece] |= mask; // set bitboard using that mask

    // set corresponding bitboards
    if (piece <= K)
        whitePieces |= mask;
    else
        blackPieces |= mask;
    occupied |= mask;
}

// update castling rights after a move
void UpdateCastlingRights(int piece, int from, int to, int captured)
{
    // king moves remove both castling rights for that side
    if (piece == K)
        castle &= ~(WHITE_CASTLE_K | WHITE_CASTLE_Q);
    else if (piece == k)
        castle &= ~(BLACK_CASTLE_K | BLACK_CASTLE_Q);

    // rook moves
    if (piece == R)
    {
        if (from == 0)
            castle &= ~WHITE_CASTLE_Q;
        else if (from == 7)
            castle &= ~WHITE_CASTLE_K;
    }
    else if (piece == r)
    {
        if (from == 56)
            castle &= ~BLACK_CASTLE_Q;
        else if (from == 63)
            castle &= ~BLACK_CASTLE_K;
    }

    // rook captures
    if (captured == R)
    {
        if (to == 0)
            castle &= ~WHITE_CASTLE_Q;
        else if (to == 7)
            castle &= ~WHITE_CASTLE_K;
    }
    else if (captured == r)
    {
        if (to == 56)
            castle &= ~BLACK_CASTLE_Q;
        else if (to == 63)
            castle &= ~BLACK_CASTLE_K;
    }
}
