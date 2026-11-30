using System;
using System.Collections.Generic;

namespace IrisEngSettings
{
    /// Which renderer the game is to draw through.
    ///
    /// This is the player's choice and lives in their own settings.ini,
    /// under [render], beside the display settings. The install has an
    /// opinion of its own in engine.ini and the player's answer wins
    /// over it -- which is why this program writes the player's file
    /// and never touches the install's.
    ///
    /// It is also what decides everything else this window shows. The
    /// screens and the modes are enumerated through the renderer that
    /// has been chosen, because the numbers that get written are only
    /// meaningful to the renderer that will read them: a mode index is
    /// an index into Direct3D's own list, and the depth format is its
    /// idea rather than a property of the screen.
    internal sealed class RendererChoice
    {
        /// What goes in the ini. The engine matches these without
        /// regard to case and takes several spellings of each; these
        /// are the short ones, which are what engine.ini ships with.
        public const string D3DKey = "d3d";
        public const string OpenGLKey = "gl";

        public string Key;
        public string Name;

        private RendererChoice(string key, string name) { Key = key; Name = name; }

        public static readonly RendererChoice D3D =
            new RendererChoice(D3DKey, "Direct3D 9");
        public static readonly RendererChoice OpenGL =
            new RendererChoice(OpenGLKey, "OpenGL");

        public override string ToString() { return Name; }

        /// The renderers this machine could actually run, in the order
        /// the engine prefers them.
        ///
        /// Direct3D is not built off Windows, so offering it there
        /// would be offering a choice that leaves the game drawing
        /// through OpenGL anyway -- the engine treats a renderer that
        /// cannot run as a preference it could not meet, says so in
        /// its log, and carries on. Better not to ask.
        public static List<RendererChoice> Available()
        {
            var list = new List<RendererChoice>();

            if (OperatingSystem.IsWindows())
                list.Add(D3D);
            list.Add(OpenGL);
            return list;
        }

        /// The renderer a name in the ini means, or null for a name
        /// none of them answers to.
        ///
        /// The spellings are the engine's own: gdi.c matches a
        /// renderer's name and its aliases, and a file that says
        /// "opengl" or "direct3d" means what it says. Anything else is
        /// no choice at all rather than a wrong one, and the caller
        /// falls back to what the machine prefers.
        public static RendererChoice FromIni(string value)
        {
            if (string.IsNullOrEmpty(value))
                return null;

            string v = value.Trim();

            if (Same(v, "gl") || Same(v, "opengl") || Same(v, "ogl"))
                return OpenGL;
            if (Same(v, "d3d") || Same(v, "d3d9") || Same(v, "direct3d")
                || Same(v, "directx"))
                return D3D;
            return null;
        }

        private static bool Same(string a, string b)
        {
            return string.Equals(a, b, StringComparison.OrdinalIgnoreCase);
        }

        /// Where this renderer's screens and modes come from.
        public IDisplayBackend MakeBackend()
        {
            if (this == D3D)
                return new Direct3DBackend();
            return new OpenGLBackend();
        }
    }
}
