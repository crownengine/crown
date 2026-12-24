.. meta::
    :description: Create and assign materials in Crown and update them at runtime with Lua.

=========
Materials
=========

Materials in Crown are resources with the ``.material`` extension. They define
the shading (i.e. the visual appearance) of objects in the scene.

.. figure:: images/materials.png
   :align: center

   Some materials displayed in the Project Browser.

At the technical level, a material binds a shader together with its options
and parameters (uniforms and samplers). For example, the built-in
``core/units/primitive`` material uses the shader named ``mesh`` and assigns
values appropriate to primitive objects to all uniforms that shader exposes.

Creating Materials
==================

Materials are normally created indirectly by the :ref:`importers
<importing_resources>` when you bring in external resources.

For instance:

* Importing a 3D scene automatically generates the required ``.material``
  resources
* Importing sprites also produces associated material resources

You can also create standalone materials directly in the :ref:`Level Editor
<level_editor>`:

1. Open the :ref:`Project Browser`
2. Right-click inside the target folder
3. Choose ``New Material...``
4. Give it a unique name and confirm

Assigning Materials to Units
============================

Materials are assigned to units through their rendering components. The ``Mesh
Renderer`` component for example exposes a ``Material`` property.

.. figure:: images/mesh_renderer_material.svg
   :align: center

   The Material selector in the Mesh Renderer component.

Click the folder icon next to the material's name to open the Material Chooser
and pick the desired material from the list.

You can also assign materials programmatically at runtime via the
:ref:`RenderWorld <lua_render_world>` Lua API.

Modifying Material properties
=============================

Once a material is assigned, you can modify its properties dynamically from Lua
scripts using the :ref:`Material <lua_material>` API.

Predefined shader uniforms
==========================

The renderer supplies the following uniforms to shaders that include the
``common`` block from ``core/shaders/common.shader``.

.. list-table::
   :header-rows: 1

   * - Name
     - Shader type
     - Value
   * - ``u_viewRect``
     - ``vec4``
     - Viewport origin and size in pixels, as ``(x, y, width, height)``.
   * - ``u_viewTexel``
     - ``vec4``
     - ``.xy`` contains ``(1 / width, 1 / height)`` for the viewport.
       Only these two components are defined.
   * - ``u_view``
     - ``mat4``
     - World space to view space.
   * - ``u_invView``
     - ``mat4``
     - View space to world space.
   * - ``u_proj``
     - ``mat4``
     - View space to clip space.
   * - ``u_invProj``
     - ``mat4``
     - Clip space to view space.
   * - ``u_viewProj``
     - ``mat4``
     - World space to clip space.
   * - ``u_invViewProj``
     - ``mat4``
     - Clip space to world space.
   * - ``u_model``
     - ``mat4[BGFX_CONFIG_MAX_BONES]``
     - Model-to-world transforms for the draw. Use ``u_model[0]`` for the
       first transform.
   * - ``u_modelView``
     - ``mat4``
     - Model space to view space.
   * - ``u_invModelView``
     - ``mat4``
     - View space to model space.
   * - ``u_modelViewProj``
     - ``mat4``
     - Model space to clip space.
   * - ``u_alphaRef``
     - ``float``
     - Alpha reference value from the draw's render state, normalized to
       the range 0–1.
   * - ``u_time``
     - ``float``
     - Elapsed game time in seconds since the world was created.
