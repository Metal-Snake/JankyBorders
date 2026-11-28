#pragma once
// Converts configuration scripts of upstream JankyBorders (shell scripts
// that call borders) into the option-list format, without running them.
//
// Supported: "borders <options>" calls (also with "exec", a trailing "&",
// line continuations and several calls), single- and double-quoted words,
// comments, plain variable assignments that are never used, "set ..." and
// arrays as in the upstream example:
//
//   options=( style=round width=6.0 )
//   borders "${options[@]}"
//
// Anything that needs a shell to evaluate (variables, $(...), `...`, if,
// pipes, redirections, other commands) cannot be converted; the converter
// then reports the line.
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "config_file.h"

#define CONVERT_MAX_TOKENS 1024
#define CONVERT_MAX_ARRAYS 16

enum convert_token_kind {
  CONVERT_WORD,         // a shell word
  CONVERT_END,          // end of a command (newline or ';')
  CONVERT_ARRAY_OPEN,   // "name=(" - the word before holds "name="
  CONVERT_ARRAY_CLOSE,  // ")"
};

struct convert_token {
  enum convert_token_kind kind;
  char* text;              // for words: the unquoted text
  bool array_expansion;    // the word is exactly ${name[@]}; text = name
  bool other_expansion;    // contains $..., `...` that a shell would expand
  int line;
};

struct convert_result {
  struct convert_token tokens[CONVERT_MAX_TOKENS];
  int token_count;
  char* comments;          // whole-line comments, one per line
  size_t comments_length;
  char error[256];
};

static inline void convert_fail(struct convert_result* result, int line,
                                const char* message) {
  if (!result->error[0]) {
    snprintf(result->error, sizeof(result->error), "line %d: %s", line,
             message);
  }
}

static inline bool convert_add_token(struct convert_result* result,
                                     enum convert_token_kind kind,
                                     char* text, int line) {
  if (result->token_count >= CONVERT_MAX_TOKENS) {
    convert_fail(result, line, "the script is too long");
    free(text);
    return false;
  }
  struct convert_token* token = &result->tokens[result->token_count++];
  memset(token, 0, sizeof(*token));
  token->kind = kind;
  token->text = text;
  token->line = line;
  return true;
}

static inline void convert_add_comment(struct convert_result* result,
                                       const char* start, size_t length) {
  char* grown = realloc(result->comments,
                        result->comments_length + length + 2);
  if (!grown) return;
  result->comments = grown;
  memcpy(result->comments + result->comments_length, start, length);
  result->comments_length += length;
  result->comments[result->comments_length++] = '\n';
  result->comments[result->comments_length] = '\0';
}

static inline bool convert_is_name_character(char character) {
  return (character >= 'a' && character <= 'z')
         || (character >= 'A' && character <= 'Z')
         || (character >= '0' && character <= '9') || character == '_';
}

// Matches "${name[@]}" at cursor; stores the name and returns its length in
// the script, or 0.
static inline size_t convert_match_array_expansion(const char* cursor,
                                                   char* name,
                                                   size_t name_size) {
  if (cursor[0] != '$' || cursor[1] != '{') return 0;
  const char* start = cursor + 2;
  const char* end = start;
  while (convert_is_name_character(*end)) end++;
  if (end == start || strncmp(end, "[@]}", 4) != 0) return 0;
  size_t length = (size_t)(end - start);
  if (length >= name_size) return 0;
  memcpy(name, start, length);
  name[length] = '\0';
  return (size_t)(end + 4 - cursor);
}

// Splits the script into tokens. Returns false on a syntax the converter
// does not support.
static inline bool convert_tokenize(const char* script,
                                    struct convert_result* result) {
  const char* cursor = script;
  int line = 1;
  bool command_started = false;  // a word was read in the current command

  // The shebang line is dropped.
  if (cursor[0] == '#' && cursor[1] == '!') {
    while (*cursor && *cursor != '\n') cursor++;
  }

  while (*cursor) {
    char character = *cursor;
    if (character == ' ' || character == '\t' || character == '\r') {
      cursor++;
      continue;
    }
    if (character == '\\' && cursor[1] == '\n') {
      cursor += 2;
      line++;
      continue;
    }
    if (character == '\n' || character == ';') {
      if (!convert_add_token(result, CONVERT_END, NULL, line)) return false;
      if (character == '\n') line++;
      command_started = false;
      cursor++;
      continue;
    }
    if (character == '#') {
      const char* start = cursor;
      while (*cursor && *cursor != '\n') cursor++;
      // Keep comments that stand on their own line.
      if (!command_started) {
        convert_add_comment(result, start, (size_t)(cursor - start));
      }
      continue;
    }
    if (character == '&') {
      if (cursor[1] == '&') {
        convert_fail(result, line, "'&&' cannot be converted");
        return false;
      }
      cursor++;  // running in the background does not matter here
      continue;
    }
    if (character == '|' || character == '<' || character == '>'
        || character == '(' || character == '{' || character == '}') {
      convert_fail(result, line, "pipes, redirections and groups cannot be "
                   "converted");
      return false;
    }
    if (character == ')') {
      if (!convert_add_token(result, CONVERT_ARRAY_CLOSE, NULL, line)) {
        return false;
      }
      cursor++;
      continue;
    }

    // A word. Its unquoted text is never longer than the rest of the script.
    char* word = malloc(strlen(cursor) + 1);
    if (!word) {
      convert_fail(result, line, "out of memory");
      return false;
    }
    size_t length = 0;
    int word_line = line;
    bool array_expansion = false;
    bool other_expansion = false;
    bool opens_array = false;

    while (*cursor) {
      character = *cursor;
      if (character == ' ' || character == '\t' || character == '\r'
          || character == '\n' || character == ';' || character == '&'
          || character == '|' || character == '<' || character == '>'
          || character == ')') {
        break;
      }
      if (character == '(') {
        if (length > 0 && word[length - 1] == '=') {
          opens_array = true;
          cursor++;
        } else {
          other_expansion = true;  // a subshell or similar
          cursor++;
        }
        break;
      }
      if (character == '\\') {
        if (cursor[1] == '\n') {
          cursor += 2;
          line++;
          continue;
        }
        if (cursor[1]) word[length++] = cursor[1];
        cursor += cursor[1] ? 2 : 1;
        continue;
      }
      if (character == '\'') {
        cursor++;
        while (*cursor && *cursor != '\'') {
          if (*cursor == '\n') line++;
          word[length++] = *cursor++;
        }
        if (*cursor != '\'') {
          convert_fail(result, word_line, "unterminated quote");
          free(word);
          return false;
        }
        cursor++;
        continue;
      }
      if (character == '"') {
        cursor++;
        // "${name[@]}" as the whole word is the upstream array call.
        char name[64];
        size_t matched = convert_match_array_expansion(cursor, name,
                                                       sizeof(name));
        if (matched && length == 0 && cursor[matched] == '"') {
          memcpy(word, name, strlen(name) + 1);
          length = strlen(name);
          array_expansion = true;
          cursor += matched + 1;
          continue;
        }
        while (*cursor && *cursor != '"') {
          if (*cursor == '\\' && cursor[1]
              && strchr("$`\"\\\n", cursor[1])) {
            if (cursor[1] == '\n') {
              line++;
            } else {
              word[length++] = cursor[1];
            }
            cursor += 2;
            continue;
          }
          if (*cursor == '$' || *cursor == '`') other_expansion = true;
          if (*cursor == '\n') line++;
          word[length++] = *cursor++;
        }
        if (*cursor != '"') {
          convert_fail(result, word_line, "unterminated quote");
          free(word);
          return false;
        }
        cursor++;
        continue;
      }
      if (character == '$' || character == '`') {
        char name[64];
        size_t matched = convert_match_array_expansion(cursor, name,
                                                       sizeof(name));
        if (matched && length == 0) {
          memcpy(word, name, strlen(name) + 1);
          length = strlen(name);
          array_expansion = true;
          cursor += matched;
          continue;
        }
        other_expansion = true;
      }
      word[length++] = *cursor++;
    }
    word[length] = '\0';
    // The buffer was sized for the rest of the script; keep only the word.
    char* shrunk = realloc(word, length + 1);
    if (shrunk) word = shrunk;

    if (!convert_add_token(result, CONVERT_WORD, word, word_line)) {
      return false;
    }
    struct convert_token* token = &result->tokens[result->token_count - 1];
    token->array_expansion = array_expansion;
    token->other_expansion = other_expansion;
    command_started = true;
    if (opens_array
        && !convert_add_token(result, CONVERT_ARRAY_OPEN, NULL, line)) {
      return false;
    }
  }
  return convert_add_token(result, CONVERT_END, NULL, line);
}

static inline void convert_free(struct convert_result* result) {
  for (int i = 0; i < result->token_count; ++i) free(result->tokens[i].text);
  free(result->comments);
  result->token_count = 0;
  result->comments = NULL;
}

struct convert_array {
  char name[64];
  int first_token;  // index of the first word inside the parentheses
  int word_count;
};

// Appends one option line to the output buffer.
static inline bool convert_append_line(char** output, size_t* length,
                                       size_t* capacity, const char* text) {
  size_t needed = *length + strlen(text) + 2;
  if (needed > *capacity) {
    size_t new_capacity = needed * 2;
    char* grown = realloc(*output, new_capacity);
    if (!grown) return false;
    *output = grown;
    *capacity = new_capacity;
  }
  memcpy(*output + *length, text, strlen(text));
  *length += strlen(text);
  (*output)[(*length)++] = '\n';
  (*output)[*length] = '\0';
  return true;
}

// Converts a script into an option list. Returns the new text (to be freed
// by the caller) or NULL; then error holds the reason, e.g.
// "line 4: '$color' needs a shell".
static inline char* config_convert_script(const char* script,
                                          const char* source_name,
                                          char* error, size_t error_size) {
  struct convert_result* result = calloc(1, sizeof(struct convert_result));
  if (!result) {
    snprintf(error, error_size, "out of memory");
    return NULL;
  }

  char* output = NULL;
  size_t output_length = 0;
  size_t output_capacity = 0;
  struct convert_array arrays[CONVERT_MAX_ARRAYS];
  int array_count = 0;
  bool calls_borders = false;
  char header[512];

  if (!convert_tokenize(script, result)) goto failed;

  snprintf(header, sizeof(header),
           "# Converted from the script %s by borders", source_name);
  if (!convert_append_line(&output, &output_length, &output_capacity,
                           header)) {
    goto out_of_memory;
  }
  if (result->comments) {
    // Comments were collected with newlines already; strip the last one.
    result->comments[result->comments_length - 1] = '\0';
    if (!convert_append_line(&output, &output_length, &output_capacity,
                             result->comments)) {
      goto out_of_memory;
    }
  }
  if (!convert_append_line(&output, &output_length, &output_capacity, "")) {
    goto out_of_memory;
  }

  for (int i = 0; i < result->token_count; ) {
    struct convert_token* token = &result->tokens[i];
    if (token->kind == CONVERT_END) {
      i++;
      continue;
    }
    if (token->kind != CONVERT_WORD) {
      convert_fail(result, token->line, "unexpected ')'");
      goto failed;
    }

    // name=( words ) - an array assignment
    if (i + 1 < result->token_count
        && result->tokens[i + 1].kind == CONVERT_ARRAY_OPEN) {
      if (array_count >= CONVERT_MAX_ARRAYS) {
        convert_fail(result, token->line, "too many arrays");
        goto failed;
      }
      struct convert_array* array = &arrays[array_count++];
      size_t name_length = strlen(token->text) - 1;  // without '='
      if (name_length == 0 || name_length >= sizeof(array->name)) {
        convert_fail(result, token->line, "invalid array name");
        goto failed;
      }
      memcpy(array->name, token->text, name_length);
      array->name[name_length] = '\0';
      array->first_token = i + 2;
      array->word_count = 0;
      int j = i + 2;
      while (j < result->token_count
             && result->tokens[j].kind != CONVERT_ARRAY_CLOSE) {
        if (result->tokens[j].kind == CONVERT_WORD) {
          if (result->tokens[j].other_expansion
              || result->tokens[j].array_expansion) {
            convert_fail(result, result->tokens[j].line,
                         "a value in the array needs a shell to evaluate");
            goto failed;
          }
          // END tokens inside the parentheses are only line breaks.
          array->word_count++;
        }
        j++;
      }
      if (j >= result->token_count) {
        convert_fail(result, token->line, "unterminated array");
        goto failed;
      }
      i = j + 1;
      continue;
    }

    // Collect the words of this command.
    int first = i;
    int last = i;
    while (last < result->token_count
           && result->tokens[last].kind == CONVERT_WORD) {
      last++;
    }
    int command = first;
    if (strcmp(result->tokens[command].text, "exec") == 0) command++;

    const char* name = command < last ? result->tokens[command].text : "";
    if (command < last && config_word_is_borders(name, strlen(name))) {
      calls_borders = true;
      for (int k = command + 1; k < last; ++k) {
        struct convert_token* argument = &result->tokens[k];
        if (argument->array_expansion) {
          struct convert_array* array = NULL;
          for (int a = 0; a < array_count; ++a) {
            if (strcmp(arrays[a].name, argument->text) == 0) {
              array = &arrays[a];
            }
          }
          if (!array) {
            convert_fail(result, argument->line, "unknown array");
            goto failed;
          }
          for (int w = array->first_token, added = 0;
               added < array->word_count; ++w) {
            if (result->tokens[w].kind != CONVERT_WORD) continue;
            if (!convert_append_line(&output, &output_length,
                                     &output_capacity,
                                     result->tokens[w].text)) {
              goto out_of_memory;
            }
            added++;
          }
        } else if (argument->other_expansion) {
          convert_fail(result, argument->line,
                       "an option uses a shell variable or command");
          goto failed;
        } else if (strchr(argument->text, '\n')) {
          convert_fail(result, argument->line, "an option spans lines");
          goto failed;
        } else if (!convert_append_line(&output, &output_length,
                                        &output_capacity, argument->text)) {
          goto out_of_memory;
        }
      }
    } else if (command < last && strcmp(name, "set") == 0) {
      // Shell options such as "set -e" do not matter here.
    } else if (command == first && last == first + 1
               && strchr(name, '=') && name[0] != '='
               && !result->tokens[first].other_expansion) {
      // A plain assignment; using it later would fail as an expansion.
    } else {
      char message[160];
      snprintf(message, sizeof(message), "'%.60s' cannot be converted",
               name);
      convert_fail(result, result->tokens[first].line, message);
      goto failed;
    }
    i = last;
  }

  if (!calls_borders) {
    convert_fail(result, 1, "the script does not call borders");
    goto failed;
  }
  convert_free(result);
  free(result);
  return output;

out_of_memory:
  convert_fail(result, 0, "out of memory");
failed:
  snprintf(error, error_size, "%s", result->error);
  convert_free(result);
  free(result);
  free(output);
  return NULL;
}
