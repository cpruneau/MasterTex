# Benchmarks for Section 6

    cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DS=/path/to/MasterTex/src
    cmake --build build
    python3 gen.py p/s3 10 9 8        # folder, chapters, sections per chapter, paragraphs per section
    ./build/bench p/s3/main.tex 1000  # master file, number of random restructures (0: timing only)

Cases in the paper: `0 0 0`, `3 3 4`, `10 9 8`, `40 24 8`, `200 49 8`; 1000 restructures on the
third and 200 on the fourth. Use generated folders only: the program modifies and restores the files.
