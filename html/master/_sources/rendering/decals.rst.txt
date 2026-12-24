.. meta::
    :description: Project textures onto surfaces in Crown and control which meshes receive decals.

======
Decals
======

A decal projects a texture onto surfaces inside a box. Choose ``Spawn`` ->
``Decal`` in the :ref:`Menubar <Editor overview>`, then assign a ``Texture``
in the :ref:`Inspector`.

Point the arrow (the unit's negative Z axis) towards the surface. Scale the
unit along X and Y to adjust the width and height of the decal, and along Z
to adjust the projection depth.

Use ``Color`` to tint the texture and ``Opacity`` to adjust its transparency.
When decals overlap, the one with the highest ``Sort Order`` appears on top.

Receiving decals
================

Use ``Render Layer`` on the Mesh Renderer to assign a mesh to one or more
layers. A decal affects opaque and masked meshes on any layer included in
its ``Cull Mask``.

To exclude a material, enable ``Disable Decals`` in the Material Editor.

Crown renders up to 32 visible decals per frame, giving priority to those
nearest the camera. Use the :ref:`Render Config` to adjust the size of the
texture atlas shared by decals and light cookies.
