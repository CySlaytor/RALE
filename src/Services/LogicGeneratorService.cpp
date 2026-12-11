#include "LogicGeneratorService.h"

#include "../Definitions/RaLogicSyntax.h"
#include "../Utilities/LogicFormatter.h"

#include <QRegularExpression>

#include <algorithm>

namespace RALE {

void LogicGeneratorService::ApplyGeneratorRules(QList<AchievementConditionGroup>& activeGroups,
                                                const QMap<int, GeneratorDefinition>& generatorRules) {
    QList<int> processedIndices = generatorRules.keys();
    std::sort(processedIndices.begin(), processedIndices.end());

    for (int masterIndex : processedIndices) {
        if (masterIndex >= activeGroups.size())
            continue;

        const auto& def = generatorRules.value(masterIndex);

        if (def.IsArray) {
            // Array Mode: Append generated logic to the SAME group.
            // No groups are inserted in this branch, so the reference stays valid.
            // The 'Template' is the set of conditions that existed before generation.
            // The TriggerViewModel takes care of truncating the group to the TemplateConditionCount
            // before calling this service, so 'arrayGroup.Conditions' currently contains ONLY the template.
            auto& arrayGroup = activeGroups[masterIndex];

            // We need to capture the current template conditions to clone them
            QList<AchievementCondition> templateConditions;
            if (def.DuplicateSelectedOnly) {
                // Keep Add Address chains attached to their terminating condition so pointer chains stay intact
                QList<QList<AchievementCondition>> units;
                QList<AchievementCondition> currentUnit;
                for (const auto& c : arrayGroup.Conditions) {
                    currentUnit.append(c.Clone());
                    if (c.Flag != "Add Address") {
                        units.append(currentUnit);
                        currentUnit.clear();
                    }
                }
                if (!currentUnit.isEmpty())
                    units.append(currentUnit);

                for (const auto& unit : units) {
                    bool unitMatches = false;
                    QStringList chainPath;
                    for (const auto& c : unit) {
                        if (c.Flag == "Add Address") {
                            if (RaLogicSyntax::MemoryTypes.contains(c.LeftOperand.Type) && !c.LeftOperand.Value.trimmed().isEmpty()) {
                                chainPath.append(LogicFormatter::NormalizeAddress(c.LeftOperand.Value));
                                for (const auto& rule : def.Rules) {
                                    if (OperandMatchesRule(c.LeftOperand, chainPath, rule)) {
                                        unitMatches = true;
                                        break;
                                    }
                                }
                            }
                        } else {
                            if (RaLogicSyntax::MemoryTypes.contains(c.LeftOperand.Type) && !c.LeftOperand.Value.trimmed().isEmpty()) {
                                QStringList leftPath = chainPath;
                                leftPath.append(LogicFormatter::NormalizeAddress(c.LeftOperand.Value));
                                for (const auto& rule : def.Rules) {
                                    if (OperandMatchesRule(c.LeftOperand, leftPath, rule)) {
                                        unitMatches = true;
                                        break;
                                    }
                                }
                            }
                            if (!unitMatches && RaLogicSyntax::MemoryTypes.contains(c.RightOperand.Type) &&
                                !c.RightOperand.Value.trimmed().isEmpty()) {
                                QStringList rightPath = {LogicFormatter::NormalizeAddress(c.RightOperand.Value)};
                                for (const auto& rule : def.Rules) {
                                    if (OperandMatchesRule(c.RightOperand, rightPath, rule)) {
                                        unitMatches = true;
                                        break;
                                    }
                                }
                            }
                            chainPath.clear();
                        }
                        if (unitMatches)
                            break;
                    }
                    if (unitMatches) {
                        for (const auto& c : unit)
                            templateConditions.append(c);
                    }
                }
            } else {
                for (const auto& c : arrayGroup.Conditions)
                    templateConditions.append(c.Clone());
            }

            // Generate N copies
            for (int i = 1; i <= def.Copies; i++) {
                const QList<AchievementCondition> generated = CloneAndApplyRules(templateConditions, def, i);
                for (const auto& newCond : generated)
                    arrayGroup.Conditions.append(newCond);
            }
        } else {
            // Copy the master group: inserting generated groups below can reallocate
            // the QList's storage, which would leave a reference dangling (unlike C# class refs).
            AchievementConditionGroup masterGroup = activeGroups.at(masterIndex);

            // Normal Mode: Generate NEW groups (Alts)
            while (activeGroups.size() <= masterIndex + def.Copies) {
                AchievementConditionGroup tempGroup;
                tempGroup.GroupName = "Temp";
                activeGroups.insert(masterIndex + 1, tempGroup);
            }

            for (int i = 1; i <= def.Copies; i++) {
                int targetGroupIndex = masterIndex + i;
                auto& targetGroup = activeGroups[targetGroupIndex];

                QString baseName = masterGroup.GroupName;
                static const QRegularExpression hashRegex(R"( #\d+)");
                if (baseName.contains(" #"))
                    baseName.remove(hashRegex);
                targetGroup.GroupName = QString("%1 (+%2)").arg(baseName).arg(i);

                targetGroup.Conditions = CloneAndApplyRules(masterGroup.Conditions, def, i);
            }
        }
    }
}

bool LogicGeneratorService::OperandMatchesAddress(const Operand& op, const QString& targetAddress) const {
    if (op.Value.isEmpty())
        return false;
    if (!RaLogicSyntax::MemoryTypes.contains(op.Type))
        return false;

    QString cleanTarget = targetAddress.startsWith("0x", Qt::CaseInsensitive) ? targetAddress.mid(2) : targetAddress;
    QString cleanOp = op.Value.startsWith("0x", Qt::CaseInsensitive) ? op.Value.mid(2) : op.Value;

    bool targetOk = false;
    uint64_t targetVal = cleanTarget.toULongLong(&targetOk, 16);
    bool opOk = false;
    uint64_t opVal = cleanOp.toULongLong(&opOk, 16);

    return (targetOk && opOk) ? (opVal == targetVal) : (cleanOp.compare(cleanTarget, Qt::CaseInsensitive) == 0);
}

bool LogicGeneratorService::OperandMatchesRule(const Operand& op, const QStringList& opPath, const GeneratorRule& rule) const {
    if (!rule.SourcePath.isEmpty()) {
        return RaLogicSyntax::MemoryTypes.contains(op.Type) && opPath == rule.SourcePath;
    }
    return OperandMatchesAddress(op, rule.SourceAddress);
}

QList<AchievementCondition> LogicGeneratorService::CloneAndApplyRules(const QList<AchievementCondition>& sourceConditions,
                                                                        const GeneratorDefinition& def, int multiplier) {
    QList<AchievementCondition> cloned;
    cloned.reserve(sourceConditions.size());
    QStringList chainPath;

    for (const auto& cond : sourceConditions) {
        AchievementCondition newCond = cond.Clone();
        if (cond.Flag == "Add Address") {
            if (RaLogicSyntax::MemoryTypes.contains(cond.LeftOperand.Type) && !cond.LeftOperand.Value.trimmed().isEmpty()) {
                chainPath.append(LogicFormatter::NormalizeAddress(cond.LeftOperand.Value));
                for (const auto& rule : def.Rules) {
                    if (OperandMatchesRule(cond.LeftOperand, chainPath, rule)) {
                        ApplyOffsetToOperand(newCond.LeftOperand, rule.Stride, multiplier);
                    }
                }
            }
        } else {
            if (RaLogicSyntax::MemoryTypes.contains(cond.LeftOperand.Type) && !cond.LeftOperand.Value.trimmed().isEmpty()) {
                QStringList leftPath = chainPath;
                leftPath.append(LogicFormatter::NormalizeAddress(cond.LeftOperand.Value));
                for (const auto& rule : def.Rules) {
                    if (OperandMatchesRule(cond.LeftOperand, leftPath, rule)) {
                        ApplyOffsetToOperand(newCond.LeftOperand, rule.Stride, multiplier);
                    }
                }
            }
            if (RaLogicSyntax::MemoryTypes.contains(cond.RightOperand.Type) && !cond.RightOperand.Value.trimmed().isEmpty()) {
                QStringList rightPath = {LogicFormatter::NormalizeAddress(cond.RightOperand.Value)};
                for (const auto& rule : def.Rules) {
                    if (OperandMatchesRule(cond.RightOperand, rightPath, rule)) {
                        ApplyOffsetToOperand(newCond.RightOperand, rule.Stride, multiplier);
                    }
                }
            }
            chainPath.clear();
        }
        cloned.append(newCond);
    }

    return cloned;
}

void LogicGeneratorService::ApplyOffsetToOperand(Operand& op, int stride, int multiplier) {
    if (op.Value.isEmpty() || !RaLogicSyntax::MemoryTypes.contains(op.Type))
        return;

    QString cleanOp = op.Value.startsWith("0x", Qt::CaseInsensitive) ? op.Value.mid(2) : op.Value;
    bool opOk = false;
    uint64_t opVal = cleanOp.toULongLong(&opOk, 16);

    if (opOk) {
        int64_t baseVal = static_cast<int64_t>(opVal);
        int64_t offset = static_cast<int64_t>(stride) * multiplier;
        int64_t newVal = baseVal + offset;
        int padding = cleanOp.length();
        // .NET "xN" formatting: negative values use two's-complement hex.
        QString hex = QString::number(static_cast<quint64>(newVal), 16);
        if (hex.length() < padding)
            hex = hex.rightJustified(padding, '0');
        op.Value = "0x" + hex;
    }
}

} // namespace RALE
