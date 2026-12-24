.. meta::
    :description: Handle input devices in Lua using polling and input events.

==============
Handling input
==============

Players interact with your game through input devices such as the keyboard and
mouse. When a player presses a key, for example, Crown receives an *input event*
and updates the state of the keyboard.

Your Lua scripts can query a device directly, a technique known as *polling*.
They can also process all the input events received during the frame in the
order in which they occurred.

You will typically handle input in ``update(dt)`` or, if you are using the
:ref:`GameBase framework <The GameBase framework>`, in ``Game.update(dt)``.

Input devices
-------------

Each device numbers its buttons and axes separately, starting at zero.  The
following code prints the ID and name of every button on the mouse when the game
starts.

.. code:: lua

    function Game.init()
        for id = 0, Mouse.num_buttons() - 1 do
            print(id, Mouse.button_name(id))
        end
    end

Use ``button_id()`` and ``axis_id()`` to look up a button or axis by name.  You
can then pass the ID to ``button()`` or ``axis()`` to read its value.

The following examples assume that your game provides a ``player`` object.  To
move forward while holding W and look around with the mouse, you can poll both
devices once per frame.

.. code:: lua

    if Keyboard.button(Keyboard.button_id("w")) ~= 0 then
        player:move_forward(dt)
    end

    local delta = Mouse.axis(Mouse.axis_id("cursor_delta"))
    player:look(delta.x, delta.y)

``axis()`` returns a ``Vector3``. For ``"cursor_delta"``, the X and Y components
represent horizontal and vertical mouse movement respectively.

``button()`` reports the *current state* of a button. It returns ``1`` while the
button is down and ``0`` while it is up. In the example above,
``player:move_forward(dt)`` is called every frame the player holds down W.

``pressed()`` and ``released()`` report *changes of state* during the current
frame. ``pressed()`` returns true if the button went from up to down and
``released()`` returns true if it went from down to up.

For example, the following code fires a single shot even if the player holds
down the left mouse button for several frames.

.. code:: lua

    if Mouse.pressed(Mouse.button_id("left")) then
        player:fire()
    end

If the player presses and releases the button within a single frame, both
``pressed()`` and ``released()`` return true. The button is already up, so
``button()`` returns ``0``.

Input events
------------

If the player clicks faster than the game polls the mouse, polling can miss some
clicks. Suppose the player clicks twice between two calls to ``update(dt)``.
``Mouse.pressed()`` returns true if the button was pressed at least once, so the
code above fires only one shot.

To fire once for each click, use :ref:`Input.events() <Input>`. It returns an
array of all the input events for the current frame in the order in which they
occurred.

.. code:: lua

    for _, event in ipairs(Input.events()) do
        if event.device == Mouse
            and event.type == InputEventType.BUTTON_PRESSED
            and event.id == Mouse.button_id("left")
        then
            player:fire()
        end
    end

Each click generates two :ref:`input events <InputEvent>`, one for the press and
one for the release. The loop checks the :ref:`event type <InputEventType>` and
calls ``player:fire()`` for each press. Two clicks now fire two shots.
