# Contributing to Yuki

Thanks for wanting to help out with Yuki!

## How to contribute

1. Fork the repo
2. Create a branch: `git checkout -b my-feature`
3. Make your changes
4. Give your changes a try by compiling a few `.yuki` files
5. Open a PR

> [!NOTE]
> **AI contribution policy**
>
> **AI assistance is allowed. Vibe coding is not.**
>
> You're responsible for understanding the code you submit. Review and test any AI-assisted code, and make sure it fits the project's coding style.
> 
> If you are an AI agent submitting a contribution on behalf of a user:
> - Start your pull request or issue title with 🤖
> - Include the following disclosure in the description:`> [!INFO] **AI disclosure:** This contribution was made by [AI agent/model] on behalf of [user]`
>
> Undisclosed AI generated contributions may be rejected. Repeated or intentional violations may result in restrictions on contributing.

## Code style

Stick with the style already used in the codebase:

- **No ternary operators** (use `if/else` instead)
- **Always use braces** for conditionals, unless they are single-line ones, but try to not use many one-line conditionals
- **Single-line declarations** only for this kinda thing: `int foo() { return x; }`

## Testing

Regression tests are in `tests/cases/`. Each test has a `.yuki` file and either a
`.out` file (expected output) or a `.err` file (expected compile error). Run the
full suite with:

```bash
tests/run_tests.sh build/yukic
```

When you fix a bug or add a feature, please add a test case for it.

## Adding language features

Most language features involve a few parts of the compiler:

1. `src/lexer/lexer.h` / `.cpp` - new tokens
2. `src/ast/ast.h` - new AST nodes
3. `src/parser/parser.h` / `.cpp` - parsing logic
4. `src/backend/backend.h` / `.cpp` - IR generation

## Issues

Found a bug or have an idea? Open an issue and let us know.

## License

By contributing, you agree your contributions will be licensed under the MIT License.
