.. meta::
    :description: Learn how to run the game, test a level and set the starting level in Crown.

=================
How a game starts
=================

Running the game
----------------

Choose ``Debug -> Run Game``. The game runs in a separate window and follows
the same boot sequence as the deployed game. In both cases, the game loads
the starting level, regardless of which level you are editing.

If you created the project without a template, you'll see an empty scene
until you :ref:`set the starting level <setting_the_starting_level>`.

Boot sequence
-------------

Crown reads :doc:`boot.config <../reference/boot_config>` to find the boot
package and the boot script.

* ``boot_package = "boot"`` tells Crown to load the resources listed in
  ``boot.package`` before running any game code.
* ``boot_script = "core/game/boot"`` tells Crown to run ``core/game/boot.lua``.
  This script runs ``main.lua``.

.. figure:: images/boot_sequence.svg
   :align: center
   :alt: The Crown Runtime starts, reads boot.config, loads boot.package and
         runs core/game/boot.lua, which runs main.lua. Crown calls Game.init()
         if defined and loads the starting level if set. It then calls
         Game.level_loaded() even if no level was loaded. Each frame, it calls
         Game.update(dt) followed by Game.render(dt).

   The boot sequence and game loop with the default boot script.

If you define ``Game.init()`` in ``main.lua``, Crown calls it once. Crown then
loads the starting level if you have set one.

Next, Crown calls ``Game.level_loaded()`` even if no level was loaded.

Each frame, Crown calls ``Game.update(dt)`` to update the game logic and
``Game.render(dt)`` before drawing the world. When the game exits, you can
use ``Game.shutdown()`` to clean up before Crown destroys the world.

Testing a level
---------------

To test the level you are editing, choose ``Debug -> Test Level``. Crown
creates a temporary copy of the level and a temporary package for it.
The game loads this copy in place of the starting level.

Testing a level doesn't change the starting level. If you haven't set one,
``Test Level`` shows the level you are editing while ``Run Game`` and the
deployed game show an empty scene.

As with ``Run Game``, the game runs in a separate window and the Console
automatically connects to the game's runtime.

To stop the test, close the game window or press the Stop Level button on
the Titlebar.

.. _setting_the_starting_level:

Setting the starting level
--------------------------

Suppose you saved a level as ``levels/city.level``. To set it as the starting
level, edit two files in the project root. In both files, use the resource
name ``levels/city`` without the ``.level`` extension.

1. **Add the level to the boot package.** Append these lines to
   ``boot.package``.

   .. code-block:: text

      level = [
          "levels/city"
      ]

   If the file already has a ``level`` list, add ``"levels/city"`` to that
   list instead.

2. **Set the starting level.** In ``main.lua``, find the line that sets
   ``game_level`` and replace ``nil`` with ``"levels/city"``.

   .. code-block:: lua

      GameBase.game_level = "levels/city"

Save both files and choose ``Debug -> Run Game``. The game should load
``levels/city`` even if you are editing a different level.
