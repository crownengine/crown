/*
 * Copyright (c) 2012-2026 Daniele Bartolini et al.
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

namespace Crown
{
[Compact]
public struct Vector2
{
	public double x;
	public double y;

	public Vector2(double x, double y)
	{
		this.x = x;
		this.y = y;
	}

	public Vector2.from_array(GLib.GenericArray<Value?> arr)
	{
		this.x = number_as_double(arr[0]);
		this.y = number_as_double(arr[1]);
	}

	public GLib.GenericArray<Value?> to_array()
	{
		GLib.GenericArray<Value?> arr = new GLib.GenericArray<Value?>();
		arr.add(this.x);
		arr.add(this.y);
		return arr;
	}

	public double dot(Vector2 b)
	{
		return this.x * b.x + this.y * b.y;
	}

	public double length_squared()
	{
		return dot(this);
	}

	public double length()
	{
		return Math.sqrt(length_squared());
	}

	public string to_string()
	{
		return "%f, %f".printf(x, y);
	}
}

public const Vector2 VECTOR2_ZERO = { 0.0, 0.0 };
public const Vector2 VECTOR2_ONE  = { 1.0, 1.0 };

} /* namespace Crown */
