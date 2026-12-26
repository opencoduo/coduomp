#include "server/standalone/scripting/script_compile_private.h"

#include "scripting/script_yy_runtime.h"

enum {
    SCRIPT_YY_INPUT_EOF = -1,
    SCRIPT_YY_EOB_ACT_CONTINUE_SCAN = 0,
    SCRIPT_YY_EOB_ACT_END_OF_FILE = 1,
    SCRIPT_YY_EOB_ACT_LAST_MATCH = 2
};

/* This generated scanner entry point exists in coduo_lnxded but not in the
 * retained Windows client scanner. Keep that target-exclusive surface beside
 * the Linux parser while the common Flex runtime remains shared. */
int32_t yyinput(void)
{
    *yy_c_buf_p = (char)yy_hold_char;

    char *yyText = yytext;
    char *bufferPosition = yy_c_buf_p;
    if (*yy_c_buf_p == '\0') {
        if (yy_c_buf_p <
            yy_current_buffer->chBuf + yy_n_chars) {
            *yy_c_buf_p = '\0';
        } else {
            ++yy_c_buf_p;
            int32_t action = yy_get_next_buffer();

            if (action == SCRIPT_YY_EOB_ACT_END_OF_FILE) {
                if (yywrap() != 0) {
                    return SCRIPT_YY_INPUT_EOF;
                }
                if (yy_did_buffer_switch_on_eof == qfalse) {
                    yyrestart(yyin);
                }
                return yyinput();
            }

            if (action == SCRIPT_YY_EOB_ACT_CONTINUE_SCAN) {
                yy_c_buf_p =
                    yytext + (bufferPosition - yyText);
            } else if (action == SCRIPT_YY_EOB_ACT_LAST_MATCH) {
                yyrestart(yyin);
                if (yywrap() != 0) {
                    return SCRIPT_YY_INPUT_EOF;
                }
                if (yy_did_buffer_switch_on_eof == qfalse) {
                    yyrestart(yyin);
                }
                return yyinput();
            }
        }
    }

    uint8_t c = (uint8_t)*yy_c_buf_p;
    *yy_c_buf_p = '\0';
    ++yy_c_buf_p;
    yy_hold_char = (uint8_t)*yy_c_buf_p;

    return c;
}
