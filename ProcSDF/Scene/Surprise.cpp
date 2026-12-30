#include "Scene/Surprise.h"
#include <random>
#include "Common/Examples.h"
#include "Common/ProjectSaver.h"
#include "Common/ShareLink.h"

void Surprise::makeScene()
{
	static std::mt19937 s_random(std::random_device{}());
	const std::vector<Example>& l_examples = getExamples();
	ProjectSaver::load(ShareLink::unpack(l_examples[s_random() % l_examples.size()].m_packedScene));
}

void Surprise::remixScene()
{
}