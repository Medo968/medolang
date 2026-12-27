# Medo DSL (`.medo`)

**Medo DSL** is a lightweight, arena-allocated scripting language designed for embedded ESP32 systems (**MedOS v6**) and cross-platform desktop/mobile CLI execution (**MedoLangs**). It runs without a garbage collector and uses a zero-allocation flash lookup table on microcontrollers.

## Quick Syntax

Medo DSL assigns variables with **`is`** (not `=`):

```medo
name is "Medo"
x is 10
y is x + 5
tal3(name + ": " + y)
```

- **Built-in output / timing / OS**: `tal3(...)`, `wait(ms)`, `millis()`, `mem()`, `syscall(...)`
- **String concatenation**: `+` works on strings and numbers
- **Lists**: Use `list_*` for native `MEDO_LIST` numeric arrays and `slist_*` for handle-based string/JSON lists

## Standard Library Builtins

When linked with `medo_stdlib` (enabled in both **MedoLangs** and **MedOS v6**):

- **String Lists**: `slist_new()`, `slist_push(h, v)`, `slist_get(h, i)`, `slist_set(h, i, v)`, `slist_pop(h)`, `slist_len(h)`, `slist_join(h, sep)`, `slist_clear(h)`
- **Dictionaries**: `dict_new()`, `dict_set(h, k, v)`, `dict_get(h, k)`, `dict_has(h, k)`, `dict_del(h, k)`, `dict_keys(h)`, `dict_len(h)`
- **Classes / Objects**: `class_new(name)`, `obj_new(cls)`, `obj_set(o, k, v)`, `obj_get(o, k)`, `obj_has(o, k)`, `obj_class(o)`
- **JSON & URL**: `json_encode(h)`, `json_decode(str)`, `json_get(str, key)`, `url_encode(str)`
- **Strings**: `str_trim(s)`, `str_upper(s)`, `str_lower(s)`, `str_contains(s, sub)`
- **Errors**: `last_error()`, `clear_error()`, `throw_err(msg)`, `is_error()` (plus `try_eval(code)` on desktop)
- **MedoMesh (ESP32)**: `mesh_init`, `mesh_mode`, `mesh_set`, `mesh_get`, `mesh_call`, `mesh_trigger`, `mesh_peers`, `mesh_node_id`, `mesh_ram_alloc`, `mesh_ram_write`, `mesh_ram_read`, `mesh_ram_free`, `mesh_job`, `mesh_best_worker`

> On `ESP_PLATFORM`, stdlib pools are lazily allocated via `calloc()` so they consume **0 B static RAM** at boot.

## Running & Building

```bash
medo                       # Start interactive REPL
medo script.medo           # Run a .medo script
```

Build from the `MedoLangs` root using `build.bat` / `build_release.bat` (Windows x64 & ARM64), `packaging/linux/build_deb.sh` (Linux `.deb`), or `packaging/android/build_android.sh` (Android/Termux). Inside **MedOS v6**, this engine lives under `components/ring2_medo/`.

## Docs
- [`../LEARN_MEDO.md`](../LEARN_MEDO.md) — Human tutorial
- [`../MEDO_AI_SPEC.md`](../MEDO_AI_SPEC.md) — Spec for AI models
- [`../RELEASE_README.md`](../RELEASE_README.md) — Cross-platform install & uninstall
