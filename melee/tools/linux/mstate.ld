/* Gathers .mstate$m input sections (rollback-tracked globals) into one output
   section and exports its bounds, replacing the MSVC .mstate$a/$z trick. */
SECTIONS
{
    .mstate : ALIGN(64)
    {
        PROVIDE_HIDDEN(fm_mstate_begin = .);
        BYTE(0)
        *(.mstate$m)
        PROVIDE_HIDDEN(fm_mstate_end = .);
    }
}
INSERT AFTER .data;
