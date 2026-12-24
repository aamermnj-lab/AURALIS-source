#pragma once

#include "Menu/AuralisSkin.h"

/** @brief Draws what sits around the page: the veil, the sun, the close button, and the actions and status under the page. */
class MenuHeaderRenderer
{
public:
	/**
	 * @brief Draws the backdrop and returns where the orbit, the list and the page go this frame.
	 *
	 * @param wide True for built-in pages, which use more of the screen than a feature's page.
	 * @param group The picked orbit group; the sun turns with it.
	 */
	static Auralis::Shell RenderFrame(bool wide, int group);
	static void RenderStatusBar();
	/** @brief Draws the small bar the menu shrinks to. */
	static void RenderMinimized();
};
