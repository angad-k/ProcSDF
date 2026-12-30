#pragma once

// A few cards for people who are here for the first time. Each one points at something and waits until they have tried it.
// It starts by itself only once, and never when a link brought a scene.
namespace Tour
{
	// Goes on top of everything else, so call it at the end of every frame.
	void draw();
	void start();
	// The top bar tells when these were clicked.
	void onSurprise();
	void onShare();
}
