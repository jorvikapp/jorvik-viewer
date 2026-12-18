# Scripts whose fate on the server is in doubt

The corpus is written from the language's documented rules. A script testing a rule the writer was not sure of
starts with `// unsure:` and is listed here until someone compiles it in world; an `ok` one that fails, or a `bad`
one that compiles, means the rule is wrong: fix the model (or drop the script), then move it out of this list.

Open: the type rules left out of step 2 of the check (types), kept under `unsure/`, which the corpus does not read.
Each is not marked until it is compiled in world; one that fails everywhere becomes a `bad` script and its rule is
checked, one that compiles goes to `ok`.

| Script | Question |
|---|---|
| unsure/list_from_value.lsl | Does `list l = 5;` fail to compile (LSO2, Mono, the Luau VM)? |
| unsure/value_into_list_arg.lsl | Does a string passed where a list is wanted (`llList2String("a", 0)`) fail? |
| unsure/key_plus_string.lsl | Does `llGetOwner() + "x"` (a key added to a string) fail? |

## Answered (compiled in world, 2026-12-06)

Compiled on the Second Life main grid; the target (Mono, the usual default, or LSO) and the region's server version were
not noted. A rule another target or grid treats differently gets its own row.

| Script | Result | Rule |
|---|---|---|
| ok/float_suffix.lsl | compiles | `1.0f`, `2.5F` |
| ok/print.lsl | compiles | `print(x)` (not in the keyword file; never marked) |
| ok/cast_negative.lsl | compiles | `(string)-1` |
| ok/member_increment.lsl | compiles | `v.z++`, `--v.y` |
| bad/for_without_condition.lsl | fails | `for (;;)`: the condition is required (now marked; was in ok/) |
| bad/state_before_default.lsl | fails | a state before `default` |
| bad/global_after_states.lsl | fails | a global after the states |
| bad/duplicate_param.lsl | fails | two parameters of one name |
| bad/event_param_type.lsl | fails | `touch_start(string n)` |
| bad/return_no_value.lsl | fails | `return;` in an `integer` function |
| bad/return_value_event.lsl | fails | `return 1;` in an event |
