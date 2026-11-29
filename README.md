# ViaMate

A high-performance chess engine written in **C**, built completely from scratch with a focus on **efficient board representation**, **legal move generation**, and **modern search techniques**.  
The engine is deployed as an autonomous bot on **Lichess**, playing real-time games via their API.

---

## About the Project

This project explores the core systems behind competitive chess engines, emphasizing correctness, speed, and extensibility.  
It serves both as a learning exercise in low-level systems programming and as a foundation for future engine strength improvements.

### Key Features
- **Bitboard-based board representation** for fast move computation
- **Fully legal move generation**, including:
  - Castling
  - En passant
  - Promotions
  - Check and pin validation
- **Magic bitboards** for sliding-piece attacks
- **Alpha–beta search with iterative deepening**
- **Search optimizations** including quiescence search, a Zobrist-hashed transposition table, and move ordering (TT move, MVV-LVA, killer moves)
- **Draw detection** for threefold repetition and the fifty-move rule
- **UCI protocol** support (`Hash`, `Move Overhead`, mate-distance reporting)
- **Deployed as a Lichess bot**, handling asynchronous I/O, time controls, and live game states

---

## Lichess Bot

The engine is live on **Lichess** as an automated bot:
- Plays rated and unrated games
- Manages real-time clocks and API events
- Communicates asynchronously using the Lichess Bot API

> This deployment validates engine correctness under real competitive conditions.

---

## Testing

Every change is checked for correctness, and every change that affects play is checked for strength.

- **`make test`**: perft node counts on 6 standard positions, plus a hash/make-undo integrity check at every node (incremental Zobrist key vs. recomputed, and full board-state restoration after `UndoMove`)
- **CI**: GitHub Actions builds with GCC and Clang and runs the test suite on every push
- **SPRT**: `scripts/sprt.sh <new> <old>` plays the two versions against each other with [fastchess](https://github.com/Disservin/fastchess) until the result is statistically significant

```bash
make test                       # correctness
scripts/sprt.sh . HEAD          # strength: uncommitted changes vs. last commit
```

---

## Roadmap
- Search: PVS, null-move pruning, late move reductions, history heuristic
- **NNUE evaluation** trained on self-play data, replacing the hand-crafted eval

---

## Built With
- **C** — low-level performance and memory control
- **Make** — build automation
- **Lichess API** — bot deployment and game management

---

## Getting Started

Follow the steps below to build and run the engine locally.

### Prerequisites
- GCC or Clang
- Make

### Installation

1. **Clone the repository**
```bash
git clone https://github.com/brandonviaje/ViaMate.git
cd ViaMate
```

2. **Build the Engine**
```bash
make 
```

3. **Run the Engine**
```bash
./viaje_engine
```

The engine speaks UCI, so it can be loaded into any chess GUI (Cute Chess, Arena, BanksiaGUI).

4. **Run the tests**
```bash
make test
```

**VS my bot [here](https://lichess.org/@/ViajeBot):** 

*Once you click the link, press “Challenge” to start!*



