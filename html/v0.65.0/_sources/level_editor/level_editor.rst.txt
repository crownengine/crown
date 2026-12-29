.. meta::
    :description: An overview of Crown's Level Editor and its tools for building and testing levels.

.. _level_editor:

===============
Editor overview
===============

The Level Editor is the first editor you see when you start Crown and the
primary workspace for most project tasks. You use it to create and edit levels,
browse project files, and access specialized editors and tools. It can also
:ref:`run the game <Running the game>`, hot-reload resources, and
communicate with the running game through the Console.

Opening a :ref:`project <project>` starts resource compilation automatically.
After Crown finishes compiling the resources, it launches the Level Editor,
which should look similar to the following image:

.. figure:: images/editor_overview.svg
   :align: center

   The Level Editor interface in its default configuration.

The Level Editor interface consists of several panels:

====== ======================= =============
Number Name                    What it shows
====== ======================= =============
1      :ref:`Project Browser`  The current project's contents.
2      :ref:`Console`          Messages from the Level Editor, the Game and other Runtimes.
3      :ref:`Inspector`        The properties of the currently selected object.
4      :ref:`Level Tree`       A hierarchical view of all the objects in the Level.
5      :ref:`Level Viewport`   The Level being edited.
6      Menubar                 Common commands for editing / debugging / opening editors etc.
7      Toolbar                 Tools and common options for editing.
8      Statusbar               Contextual info and small self-contained messages.
9      Titlebar                Start/Stop Level button, current level name and edit status.
====== ======================= =============

Layout customization
====================

Most panels are optional and can be toggled from the ``View`` menu in the
Menubar.

Press ``Ctrl+``` to show or hide the Console. When the Console is visible, press
the same shortcut to move focus to the Command Bar.
