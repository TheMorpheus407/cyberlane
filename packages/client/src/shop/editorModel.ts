// Public interface of the no-code Program editor model.
export { type Blocks, type Category, type SlotTarget, type PlainNode, type NumberDomain, isObject, isNode, clone } from "./editorPrimitives.ts";
export { CATEGORY_NAMES, humanizeName, blockName, categoryName, slotTitle, hasSlotTitle, paramLabel, hasParamLabel, valueLabel, unitLabel, readout, plainText, slotDoc, orderedSlots } from "./editorLabels.ts";
export { stepFor, tidy, clampNumber, type Scale, SLIDER_STEPS, sliderScale, sliderMax, toSlider, fromSlider, sensibleNumber } from "./editorNumbers.ts";
export { type AmountPart, AMOUNT_PARTS, amountCap, amountParts, amountValue, amountSummary } from "./editorAmounts.ts";
export { validParam, fitParam, hasDefault, type PlaceContext, placeContext, startValue, shownDefault } from "./editorDefaults.ts";
export { acceptedBlocks, blocksOfCategory, createNode, countNodes, type TypeChange, changeType } from "./editorNodes.ts";
export { type PathStep, parsePath, formatPath, childPath, nodeAt } from "./editorPaths.ts";
export { addChild, removeAt, moveAt, replaceAt, changeTypeAt, walkNodes } from "./editorEdits.ts";
export { type ParsedError, parseError, errorField, humanizeError, type PlacedError, type Placement, placeErrors } from "./editorErrors.ts";
export { nodeContext, inertParams, hasDirectHits } from "./editorContext.ts";
export { EditHistory } from "./editorHistory.ts";
