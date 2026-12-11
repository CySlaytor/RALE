#pragma once

#include "ILogicGenerator.h"

namespace RALE {

class LogicGeneratorService : public ILogicGenerator {
  public:
    void ApplyGeneratorRules(QList<AchievementConditionGroup>& activeGroups, const QMap<int, GeneratorDefinition>& generatorRules) override;

  private:
    bool OperandMatchesAddress(const Operand& op, const QString& targetAddress) const;
    bool OperandMatchesRule(const Operand& op, const QStringList& opPath, const GeneratorRule& rule) const;
    void ApplyOffsetToOperand(Operand& op, int stride, int multiplier);
    QList<AchievementCondition> CloneAndApplyRules(const QList<AchievementCondition>& sourceConditions, const GeneratorDefinition& def,
                                                     int multiplier);
};

} // namespace RALE
