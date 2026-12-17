# Click to select: implementation plan

Companion to `click-to-select-design.md`. Written against commit `5fcd230`. Items marked **(guess)** are assumptions I could not confirm from the code.

## 1. Summary of the design
1. Every selectable object gets a unique object ID, shared by all draws (meshes) of that object.
2. A new **object ID pass** renders the visible (main frustum) instances into a 2D integer target, with the pixel shader writing the object's ID.
3. **Non-blocking readback**: the result arrives 1 to 2 frames later. v1 re-renders the ID target whenever the mouse or camera moves; v2 only renders on click.
4. **Editor**: a click resolves the ID to an entity and calls `SceneOutliner::set_selected`.
5. **Outline** (later): render the selected object's draws into an off-screen mask (reusing scene depth), then turn the mask into an outline of arbitrary width.

## 2. Where it plugs in today
| Concern | Location | Notes |
|---|---|---|
| Pass list | `GraphicsThread.cpp` ~L270 (`draw_z_pre_pass`, `draw_opaque_pass`) | ID pass slots in after opaque, before `draw_post`. |
| Draw generation | `Renderer::draw_world` | Builds `DrawCall`s per mesh from `m_visibility->get_visible_instances(Main)`. `DrawCall` has no notion of which object it came from. |
| Per-draw constants | `ModelCB` (`Renderer.h`) / `ModelConstants` (`CommonScene.hlsl`, slot `Buffer_Model`) | Natural home for the object ID. |
| Render instance | `RenderWorldInstance` (`RenderWorld.h`) | No back-pointer to an entity. |
| Owner of instance | `ModelComponent::m_instance` (`SceneViewer/Components.h`) | Knows both its entity and its instance, so it is the place to stamp the ID. |
| Entity identity | `Framework::EntityHandle` (`World.h`) | `u64 id` + `u64 generation`; does not fit a single `R32_UINT` texel. |
| Viewport input | `EditorHost.cpp` viewport block (~L600) | `screen_pos`, `current_size`, `image_hovered`, `m_gizmo.is_hovered()/is_using()`. |
| Frame ring | `Perf::get_current_frame_resource_index()` | Reuse its frame count for the staging ring. |

## 3. Proposed approach (with trade-offs)

### 3.1 Object IDs
- **Recommended:** a `u32 m_object_id` on `RenderWorldInstance` (0 = "nothing"), assigned by `ModelComponent` when it creates the instance. Keep a small map `u32 -> EntityHandle` on the editor/World side.
  - Why not write `EntityHandle` directly: it is 128 bits. You could use an `R32G32_UINT` target and drop `generation`, but a dense `u32` keeps the target small and decouples rendering from the framework.
  - Generation safety: because the result is 1 to 2 frames late, look the ID up and then check `World::is_handle_valid` before selecting. A deleted entity's ID must not be reused immediately **(guess: a monotonically increasing counter is enough for an editor)**.
- Carry the ID into `DrawCall` (e.g. `u32 object_id`) when building draws in `draw_world`, so every mesh of the instance shares it, as the design requires.

### 3.2 Getting the ID to the shader
Design says "reads the object ID data from buffer data". Two options:
- **A. Add to `ModelCB`** (recommended for v1): one extra `uint g_ObjectId` + padding. It is already mapped per draw, so zero new plumbing. Watch HLSL packing: three `float4x4` then a `uint` lands in a fresh 16-byte register; pad the C++ struct to match (`u32 object_id; u32 pad[3];`).
- **B. StructuredBuffer indexed per draw**: better once draws get instanced/batched, more plumbing now.

### 3.3 The ID pass
- New `RenderPass::ObjectId`, routed through `draw_world` (same draw list, different PS) or a dedicated `draw_object_id_pass`.
- Target: `R32_UINT`, **non-MSAA**, viewport-sized, cleared to 0. Integer formats cannot be MSAA-resolved, and the shader must use `nointerpolation`/a constant for the ID.
- Depth: if MSAA is on, `m_output_dsv` is MSAA and cannot be bound with a non-MSAA RT. Simplest is a **dedicated non-MSAA depth buffer** for the ID pass with normal depth test **(guess: MSAA can be on in the editor; check `m_msaa`)**. Respect `reverse_z` when picking the depth compare (`GreaterEqual` vs `LessEqual`).
- Material state: use a single "ObjectId" VS/PS pair instead of the material's shaders. Alpha-tested materials would need the material's alpha test to avoid picking through holes (later).

### 3.4 Non-blocking readback
- Ring of N (2 or 3) **1x1 `R32_UINT` staging textures** (`D3D11_USAGE_STAGING`, `CPU_ACCESS_READ`).
- After the ID pass: `CopySubresourceRegion` the single texel under the cursor into `staging[frame % N]` with a `D3D11_BOX`. Only 4 bytes cross the bus.
- Each frame, try `Map(staging[oldest], 0, D3D11_MAP_READ, D3D11_MAP_FLAG_DO_NOT_WAIT, ...)`; on `DXGI_ERROR_WAS_STILL_DRAWING`, try again next frame. Never block.
- Tag every request with a sequence number and the mouse position so a late result is matched to the click that asked for it (the cursor may have moved since).

### 3.5 Threading
`EditorHost` runs on the main thread; rendering happens on `GraphicsThread`. Pass the pick request (pixel x/y, sequence id) in with the frame data, and hand results back through a mutex- or atomic-protected slot (`{seq, object_id}`), read by the editor next frame. Do not touch the `u32 -> EntityHandle` map from the render thread.

### 3.6 Editor
- On `ImGui::IsMouseClicked(Left)` while `viewport_interactive && !m_gizmo.is_hovered() && !m_gizmo.is_using()`: pixel = `mouse - screen_pos` (the image is 1:1 with the viewport, since `max_uv` crops the drawable texture to `m_viewport_width/height`).
- On result: 0 means clear selection; else resolve -> validate -> `m_scene_outliner.set_selected(handle)`.
- Distinguish click from camera drag (right mouse drives the camera; left click + drag should not select) **(guess on desired behaviour)**.

### 3.7 v1 vs v2
- v1 (design "first pass"): render the ID target every frame the mouse/camera moved and copy the hovered texel. Gives hover highlighting for free.
- v2: only render + copy when a click is pending. Note that a moving *object* (gizmo drag, animation) also invalidates the target, so "camera or mouse moved" is not a sufficient trigger on its own; "render on click" in v2 sidesteps that.

### 3.8 Outline (later)
- Mask pass: draw the selected object's draws into an `R8_UNORM` mask. Reusing scene depth has the same MSAA caveat as 3.3, and depth-equal testing hides occluded parts; decide whether the outline should show through walls.
- Arbitrary width: **jump flood algorithm (JFA)** gives any width in log2(width) passes; a simple dilation kernel is fine for 1 to 3 px.
- Composite in `draw_post`.

## 4. Suggested order
1. Object ID on `RenderWorldInstance` + `DrawCall` + ID map.
2. `ModelCB` field + ObjectId shaders (C++ / HLSL struct mirror).
3. ID target + depth + pass in `GraphicsThread`.
4. Staging ring + non-blocking readback + request/result handoff.
5. Editor click -> select.
6. Debug view: show the ID target in ImGui with a hashed colour per ID (cheap and very useful to verify step 3).
7. Outline.

## 5. Open questions for the owner
- Should a click select the clicked child entity or its top-level parent?
- Should outlines be visible through occluders?
- Is MSAA expected on in the editor viewport?
