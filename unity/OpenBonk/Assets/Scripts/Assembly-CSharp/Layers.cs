using System.Collections.Generic;
using System.Runtime.CompilerServices;

// Layer numbers of the game's TagManager. LayerMask.NameToLayer hashes a string in the
// engine on every call, and the projectile code asks several times per hit.
public static class Layers
{
	public const int Default = 0;
	public const int Water = 4;
	public const int Enemy = 6;
	public const int Player = 7;
	public const int Ground = 8;
	public const int Object = 12;
	public const int UiCamera = 14;
}

// Dictionary keys that are engine objects: compare the wrapper itself instead of going
// through UnityEngine.Object.Equals and the "is it destroyed" test.
public sealed class RefEq<T> : IEqualityComparer<T> where T : class
{
	public static readonly RefEq<T> I = new RefEq<T>();
	public bool Equals(T a, T b) { return (object)a == (object)b; }
	public int GetHashCode(T a) { return RuntimeHelpers.GetHashCode(a); }
}
