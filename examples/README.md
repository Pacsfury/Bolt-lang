# Examples

## Current examples

- [`examples/io.blt`](examples/io.blt) - input and output
- [`examples/math.blt`](examples/math.blt) - arithmetic
- [`examples/equality.blt`](examples/equality.blt) - equality operators (== and !=)
- [`examples/scopes.blt`](examples/scopes.blt) - scopes
- [`examples/if-else.blt`](examples/if-else.blt) - control flow
- [`examples/questions.blt`](examples/questions.blt) - io and variables
- [`examples/while.blt`](examples/while.blt) - while loops
- [`examples/import`](examples/import) - how does import work?

More examples as new features keep coming.

## Comment annotations

All examples start with a special comment, that shows us a little bit of what that example does.

Here we have an example:
```bolt
/*
    examples/
        import/
            main.blt
                -- File importing
*/
```

So the structure is:

```bolt
/*
    path/
        fromroot/
            tofile/
               filename
                    -- Description
*/
```

And for modules (files that get imported):

```bolt
/*
    path/
        fromroot/
            tofile/
               filename
                    -> File where imported
*/
```