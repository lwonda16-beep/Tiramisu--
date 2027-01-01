// tiramisu/tests/alias_stub.cs
// Minimal compile-time reference assembly used only to build the MonoGame /
// FNA alias probes. It is NEVER placed on the runtime search path: the probe
// runs in another directory and the native preload hook must resolve its
// MonoGame.Framework (or FNA) reference to FNA's Microsoft.Xna.Framework.dll.
namespace Microsoft.Xna.Framework
{
	public struct Vector2
	{
		public float X;
		public float Y;
	}
}
