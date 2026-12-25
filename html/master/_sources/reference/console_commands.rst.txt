.. meta::
    :description: Commands and arguments for debugging and profiling games in the Crown Console.

.. _console_commands:

Console commands
================

To run a command in the Command Bar, prefix its name with a colon (``:``).

.. figure:: images/console_command.png
   :align: center

   Setting the range of the graph ``foo`` with ``:graph range foo -1 1``.

crash
-----

Crash the engine for testing purposes. Accepts the following parameters:

``div_by_zero``
	Divide a number by zero.

``unaligned``
	Do an unaligned memory access.

``segfault``
	Trigger a segmentation fault.

``oom``
	Allocate too much memory.

``assert``
	Call CE_ASSERT(false).

game
----

Pause/resume the game. Accepts one of the following parameters:

``pause``
	Pause the game.

``resume``
	Resume the game.

help
----

List all commands.

unpause
-------

Resume the engine. Deprecated, use :ref:`game` instead.

pause
-----

Pause the engine. Deprecated, use :ref:`game` instead.

graph
-----

Plot selected profiler data over time. The <field> parameter must be the name
of a profiler record that the engine provides itself or one that you recorded
via the :ref:`Profiler` API. The command accepts the following
parameters:

``make <name>``
	Create a new graph.

``list``
	List all the graphs.

``range <graph> [min max]``
	Set the range of a graph. If the range is omitted, it will be automatically
	computed.

``add <graph> <field>``
	Add a field to a graph.

``remove <graph> <field>``
	Remove a field from a graph.

``hide <graph>``
	Hide a graph.

``show <graph>``
	Show a graph.

``layout <graph> <type>``
	Set the layout of a graph.
	Type can be one of: ``fill``, ``left``, ``right``, ``bottom`` or ``top``.

``color <graph> <field> <color>``
	Set the color of a field in a graph. Color can be specified as a 3- or
	6-digits hexadecimal RGB number or can be any of: ``yellow``, ``red``, ``green``
	or ``blue``.

``samples <graph> <samples>``
	Set the number of samples to show in a graph.

stat
----

Show or hide runtime statistics panels. With no parameters, the command toggles
the ``general`` panel. Available panel names are defined by the loaded stat
configuration. The command accepts the following parameters:

``<panel> [on|off]``
	Toggle the panel, or show/hide it explicitly.

``none``
	Hide all panels.

``help``
	List all available panels.

physics
-------

Configure physics debug visualization. The command accepts the following
parameters:

``debug [on|off]``
	Toggle physics debug drawing, or set it explicitly.

``scale <value>``
	Scale debug primitives. Collision shapes are never scaled. ``0`` disables scaling.

``show <parameter>``
	Show a physics visualization parameter.

``hide <parameter>``
	Hide a physics visualization parameter.

The ``show`` and ``hide`` parameters can be one of:

``joint_local_poses``
``joint_limits``
``collision_shapes``
``contact_point``
``contact_normal``

Executing commands via Lua
--------------------------

Pass the command name to ``Device.execute_console_command()`` without the
``:`` prefix. Supply each argument separately as a string or number.

For example, add these calls to ``init()`` to create the graph ``foo`` and
set its range.

.. code:: lua

	Device.execute_console_command("graph", "make", "foo")
	Device.execute_console_command("graph", "range", "foo", -1, 1)

Commands run immediately, even when no console client is connected.
The engine logs unknown commands and usage errors.
