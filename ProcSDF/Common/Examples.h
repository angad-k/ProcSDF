#pragma once
#include <vector>

// The projects in Assets/TestProcSDFFiles, packed like the ones in links.
// Run "node web/pack-examples.mjs" after changing those.
struct Example
{
	const char* m_name;
	const char* m_packedScene;
};

const std::vector<Example>& getExamples();
