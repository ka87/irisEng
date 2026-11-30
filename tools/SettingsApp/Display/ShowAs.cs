using System;
using System.Collections.Generic;

namespace IrisEngSettings
{
    /// How the game's window is to be shown.
    ///
    /// Three ways, written as two keys because that is what the engine
    /// reads: `windowed` is its own flag, and has always been, and
    /// `borderless` says which kind of fullscreen the other two are.
    /// The engine puts them back together in one place -- PLT_i_HowToShow
    /// -- so that both renderers answer it the same way.
    ///
    /// Borderless is the default, and is what the engine assumes when
    /// the file says nothing: it is what fullscreen means to a player
    /// now. It alt-tabs without a mode change, it does not black the
    /// screen on the way in or out, and a second monitor carries on
    /// working.
    ///
    /// A debugger being attached is windowed whatever is chosen here,
    /// and so is the /WINDOWED switch. Neither is this program's to
    /// write.
    internal sealed class ShowAs
    {
        public string Name;

        /// What goes in the file.
        public int Windowed;
        public int Borderless;

        private ShowAs(string name, int windowed, int borderless)
        {
            Name = name;
            Windowed = windowed;
            Borderless = borderless;
        }

        public static readonly ShowAs BorderlessFullscreen =
            new ShowAs("Borderless fullscreen", 0, 1);
        public static readonly ShowAs ExclusiveFullscreen =
            new ShowAs("Fullscreen, exclusive mode", 0, 0);
        public static readonly ShowAs InAWindow =
            new ShowAs("Windowed", 1, 1);

        public override string ToString() { return Name; }

        /// In the order they are offered. Borderless first, because it
        /// is the default and the one most players want.
        public static List<ShowAs> All()
        {
            return new List<ShowAs>
            {
                BorderlessFullscreen, ExclusiveFullscreen, InAWindow
            };
        }

        /// What the file says, read as the engine reads it: the
        /// windowed flag first, then which kind of fullscreen, and a
        /// missing `borderless` means borderless.
        public static ShowAs FromIni(int? windowed, int? borderless)
        {
            if (windowed.HasValue && windowed.Value != 0)
                return InAWindow;
            if (borderless.HasValue && borderless.Value == 0)
                return ExclusiveFullscreen;
            return BorderlessFullscreen;
        }

        /// What the chosen resolution does under this one, for the
        /// line at the bottom of the window. The resolution is always
        /// written -- it means something again as soon as another of
        /// these is chosen -- but it is not always read.
        public string ModeNote
        {
            get
            {
                if (this == BorderlessFullscreen)
                    return "the screen's own resolution is used, not the one chosen here";
                if (this == InAWindow)
                    return "the chosen resolution sizes the window; its refresh rate is not used";
                return "the chosen resolution and refresh rate are the mode taken";
            }
        }
    }
}
