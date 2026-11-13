# Contributing to Yuki

First of all, thanks for wanting to contribute!

## How to Contribute

1. Fork the repo
2. Create a branch: `git checkout -b my-feature`
3. Make your changes
4. Test them (run the compiler on some `.yuki` files)
5. Open a PR

## Code Style

We follow the existing code style in the repo:

- **Braces on the same line** (`int foo() )`
- **No ternary operators** (use `if/else` instead)
- **Always use braces** for conditionals, unless they are single-line ones, but try to not use many one-line conditionals
- **Single-line declarations** only for this kinda thing: `int foo() { return x; }`

## Testing

Regression tests live in `tests/cases/`: a `.yuki` file plus a `.out` file (expected
program output) or a `.err` file (expected compile error). Run them all with:

```bash
tests/run_tests.sh build/yukic
```

Please add a case when you fix a bug or add a feature.

## Adding Language Features

Language features typically touch multiple files:

1. `src/lexer/lexer.h` / `.cpp` - new tokens
2. `src/ast/ast.h` - new AST nodes
3. `src/parser/parser.h` / `.cpp` - parsing logic
4. `src/backend/backend.h` / `.cpp` - IR generation

## Issues

Found a bug? Have an idea? Open an issue.

## License

By contributing, you agree your contributions will be licensed under the MIT License.