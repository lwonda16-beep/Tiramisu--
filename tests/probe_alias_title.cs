// tiramisu/tests/probe_alias_title.cs
// A managed title that references MonoGame.Framework (or newer FNA.dll).
// Compiled against tests/alias_stub.cs under the alias name, then run with
// only FNA's Microsoft.Xna.Framework.dll reachable: the native assembly
// preload hook must remap the requested alias to the FNA core. Exit 0 only
// when typeof(Microsoft.Xna.Framework.Vector2) comes from an assembly named
// Microsoft.Xna.Framework that contains FNAPlatform (i.e. real FNA).
using System;
using System.Reflection;
using Microsoft.Xna.Framework;

class ProbeAliasTitle
{
	static int failures = 0;
	static int checks = 0;

	static void Check(bool cond, string name)
	{
		checks += 1;
		if (cond)
		{
			Console.WriteLine("CHECK-OK " + name);
		}
		else
		{
			failures += 1;
			Console.WriteLine("CHECK-FAIL " + name);
		}
	}

	static int Main()
	{
		Assembly self = Assembly.GetExecutingAssembly();
		string requested = null;
		foreach (AssemblyName r in self.GetReferencedAssemblies())
		{
			if (r.Name == "MonoGame.Framework" || r.Name == "FNA")
			{
				requested = r.Name;
			}
		}
		Console.WriteLine("ALIAS requested=" + (requested ?? "<none>"));
		Check(requested != null, "probe-references-mapped-name");

		Type vecType = typeof(Vector2);
		Assembly loaded = vecType.Assembly;
		string loadedName = loaded.GetName().Name;
		Console.WriteLine("ALIAS loaded=" + loadedName);
		Check(loadedName == "Microsoft.Xna.Framework",
			"alias-resolved-to-xna-core");
		Check(loaded.GetType("Microsoft.Xna.Framework.FNAPlatform") != null,
			"resolved-core-is-fna");

		Vector2 v = new Vector2();
		v.X = 1.5f;
		v.Y = -2.25f;
		Check(v.X == 1.5f && v.Y == -2.25f, "vector2-usable");

		Console.WriteLine("ALIAS-PROBE " + (checks - failures) + "/" + checks +
			" checks passed, failures=" + failures);
		if (failures == 0)
		{
			Console.WriteLine("FNA-ALIAS-OK");
			return 0;
		}
		Console.WriteLine("FNA-ALIAS-FAIL");
		return 1;
	}
}
