/* token.h: what the lexer hands to the parser.
 *
 * The lexer and the parser (through monorax.h) include this file, so they
 * agree on what a token looks like. */

#ifndef MONORAX_TOKEN_H
#define MONORAX_TOKEN_H

typedef enum { TOK_KEYWORD, TOK_NAME, TOK_NUMBER,
               TOK_SYMBOL, TOK_NEWLINE, TOK_EOF,
               TOK_STRING   /* text in "quotes"; the token includes them */
             } TokenType;

typedef struct {
    TokenType type;
    const char *start;  /* points into the source text (not copied) */
    int len;            /* how many characters long the token is    */
    int line;           /* line number, for error messages          */
} Token;

/* Split source into tokens and store them in out (room for max tokens).
 * The last token is always TOK_EOF.
 * Returns the number of tokens, or -1 after printing an error.
 * The tokens point into source, so keep source alive while using them. */
int lex(const char *source, Token *out, int max);

/* The same, but counting lines from first_line instead of 1. The parser
 * uses this for the value inside "${...}", so errors there point at the
 * line the text is on. */
int lex_from_line(const char *source, Token *out, int max, int first_line);

/* p points at the '"' that starts a text: give the character after the
 * '"' that ends it, or NULL if it doesn't end on this line. A ${...}
 * inside may hold texts of its own: "${upper("x")}". */
const char *skip_text(const char *p);

/* p points just after "${": give its closing '}', skipping the texts in
 * it, or NULL if there is none on this line. */
const char *skip_value(const char *p);

/* When not NULL, the lexer's error messages end with " in <this>": the
 * parser sets it to a fetched file's name while lexing that file. */
extern const char *lex_file_name;

/* Read a whole file into memory. Returns NULL if it cannot be read.
 * The caller must free() the result. */
char *read_file(const char *path);

#endif
