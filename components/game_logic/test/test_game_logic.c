#include <string.h>
#include <stdint.h>
#include "unity.h"
#include "game_logic.h"

TEST_CASE("testing random name", "[game_logic]")
{

  char out[NAME_LEN + 1];
  uint32_t state = 12345;

  memset(out, 'X', sizeof(out));       /* string will be filled with X letters */


  gl_name_generate(&state, out);

  TEST_ASSERT_EQUAL_INT(NAME_LEN, strlen(out));
  
  for (int i = 0; i < NAME_LEN; i++) {
        TEST_ASSERT_TRUE_MESSAGE(out[i] >= 'a' && out[i] <= 'z',
                                 "character outside a-z");
    }

    TEST_ASSERT_EQUAL_CHAR('\0', out[NAME_LEN]);
}



TEST_CASE("gl_name_generate is deterministic for the same seed", "[game_logic][name]")
{
    uint32_t s1 = 12345;
    uint32_t s2 = 12345;
    char a[NAME_LEN + 1];
    char b[NAME_LEN + 1];

    gl_name_generate(&s1, a);
    gl_name_generate(&s2, b);

    TEST_ASSERT_EQUAL_STRING(a, b);
    TEST_ASSERT_EQUAL_UINT32(s1, s2);   /* RNG сдвинулся одинаково */
}