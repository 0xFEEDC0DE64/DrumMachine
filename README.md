# DrumMachine
## Code formatting

The project uses **clang-format with Microsoft as its base style**, adjusted in
`.clang-format`: four spaces, opening code-block braces on the next line, spaces
around operators and after argument commas, and pointers/references next to the
variable name. Include order is preserved and long lines are not forcibly wrapped.
The configuration was validated with clang-format 23.1.5.

```sh
# Format selected files (recommended during normal editing):
./scripts/format-code.py widgets/trackdeck.cpp widgets/trackdeck.h
# Verify without writing:
./scripts/format-code.py --check widgets/trackdeck.cpp widgets/trackdeck.h
# Explicitly format all project sources and tests, excluding build output:
./scripts/format-code.py
```

In Qt Creator, select clang-format and the project's `.clang-format` configuration
in the editor's formatting settings. `.editorconfig` supplies indentation and
newline conventions for other editors that support it.

`.clang-tidy` enables `readability-identifier-naming` for private/protected `m_`
members, leaving public data structs alone. Run it on a translation unit using
an existing compilation database, for example:

```sh
clang-tidy -p /path/to/compilation-database widgets/trackdeck.cpp
```

Constructor initialization is a semantic convention, documented in `AGENTS.md`:
prefer `Type value{arg1, arg2};` and `Type value;` for default-constructed class
objects. clang-format does not convert parentheses to braces, remove initializer
braces, or rename members. Such edits require review: brace initialization can
select another overload, and removing value initialization can leave data
uninitialized. Keep explicit initialization where correctness requires it.
