// Plain descriptions of the effects, for the list, its search and the title.
#pragma once

#include <QString>

// "" if the effect has none.
QString EffectSummary(const QString& class_name);

// The heading and position of a category in the list.
struct CategoryInfo { QString title; int order; };
CategoryInfo DescribeCategory(const QString& category);
