#pragma once

// Asks what a 3D model of the scene is for, and then makes it with MeshExporter.
namespace MeshDialog
{
	void open();
	// Whether people are looking at the progress. The picture behind it can wait then, so that it takes no time from the model.
	bool isWorking();
	// Call it once per frame.
	void draw();
}
