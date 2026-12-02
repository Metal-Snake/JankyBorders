#include "app_rules.h"
#include "mode_options.h"
#include "parse.h"
#include <stdlib.h>

struct app_rule {
  char app[APP_NAME_MAX];
  struct mode_options options;  // one value per option
};

static struct app_rule* app_rules = NULL;
static int app_rule_count = 0;

static struct app_rule* app_rules_find(const char* app) {
  for (int i = 0; i < app_rule_count; ++i) {
    if (strcmp(app_rules[i].app, app) == 0) return &app_rules[i];
  }
  return NULL;
}

void app_rules_clear(void) {
  for (int i = 0; i < app_rule_count; ++i) {
    mode_options_clear(&app_rules[i].options);
  }
  free(app_rules);
  app_rules = NULL;
  app_rule_count = 0;
}

bool app_rules_add(const char* app, const char* option) {
  struct app_rule* rule = app_rules_find(app);
  if (!rule) {
    struct app_rule* grown = realloc(app_rules,
                                     (size_t)(app_rule_count + 1)
                                     * sizeof(struct app_rule));
    if (!grown) return false;
    app_rules = grown;
    rule = &app_rules[app_rule_count++];
    memset(rule, 0, sizeof(*rule));
    strlcpy(rule->app, app, sizeof(rule->app));
  }
  return mode_options_add(&rule->options, option);
}

bool app_rules_apply(const char* app, struct settings* settings) {
  struct app_rule* rule = app && *app ? app_rules_find(app) : NULL;
  if (!rule || !rule->options.count) return false;
  // The options were checked when they were stored.
  bool quiet = g_parse_quiet;
  g_parse_quiet = true;
  parse_settings(settings, rule->options.count, rule->options.options);
  g_parse_quiet = quiet;
  return true;
}
