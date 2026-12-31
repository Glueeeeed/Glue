#include "AST/ast.h"
#include "codegen.h"

llvm::Type *CodeGenerator::getLLVMType(const std::string &typeName, bool isNullable, bool isOwnedPtr ) {
    if (isOwnedPtr || isOwnedPointerTypeName(typeName)) {
        llvm::IntegerType* capacityType = module
                                               ? module->getDataLayout().getIntPtrType(context)
                                               : builder.getInt64Ty();
        return llvm::StructType::get(context, {builder.getPtrTy(), capacityType, builder.getPtrTy()});
    }

    llvm::Type *baseType = nullptr;
    if (typeName == "int") {
        baseType = builder.getInt32Ty();
    } else if (typeName == "small") {
        baseType = builder.getInt16Ty();
    } else if (typeName == "byte") {
        baseType = builder.getInt8Ty();
    } else if (typeName == "long") {
        baseType = builder.getInt64Ty();
    } else if (typeName == "double") baseType = builder.getDoubleTy();
    else if (typeName == "float") baseType = builder.getFloatTy();
    else if (typeName == "bool" || typeName == "boolean") baseType = builder.getInt1Ty();
    else if (typeName == "string" || isPointerTypeName(typeName)) baseType = builder.getPtrTy();
    else baseType = builder.getVoidTy();

    if (isNullable) {
        return llvm::StructType::get(context, {builder.getInt1Ty(), baseType, builder.getPtrTy()});
    }
    return baseType;
}

bool CodeGenerator::isOwnedPointerLLVMType(llvm::Type* type) const {
    auto* structType = llvm::dyn_cast_or_null<llvm::StructType>(type);
    return structType && structType->getNumElements() == 3 &&
           structType->getElementType(0)->isPointerTy() &&
           structType->getElementType(1)->isIntegerTy() &&
           structType->getElementType(2)->isPointerTy();
}

llvm::Value* CodeGenerator::getNullableHasValue(llvm::Value* value) {
    if (!value) return nullptr;
    if (isOwnedPointerLLVMType(value->getType())) {
        llvm::Value* address = builder.CreateExtractValue(value, 0, "owned.address");
        return builder.CreateIsNotNull(address, "owned.has_value");
    }
    if (value->getType()->isStructTy()) {
        return builder.CreateExtractValue(value, 0, "has_value");
    }
    if (value->getType()->isPointerTy()) {
        return builder.CreateIsNotNull(value, "has_value");
    }
    return nullptr;
}

llvm::Value* CodeGenerator::getNullablePayload(llvm::Value* value) {
    if (!value) return nullptr;
    if (value->getType()->isStructTy()) {
        return builder.CreateExtractValue(value, isOwnedPointerLLVMType(value->getType()) ? 0 : 1,
                                          "nullable.payload");
    }
    return value;
}

llvm::Value* CodeGenerator::makeNullableValue(llvm::Type* nullableType, bool hasValue, llvm::Value* innerValue,
                                               const std::string& reason, llvm::Value* capacity) {
    auto* structType = llvm::cast<llvm::StructType>(nullableType);

    if (isOwnedPointerLLVMType(structType)) {
        llvm::Type* addressType = structType->getElementType(0);
        llvm::Type* capacityType = structType->getElementType(1);
        llvm::Value* address = hasValue && innerValue
                                   ? innerValue
                                   : llvm::ConstantPointerNull::get(llvm::cast<llvm::PointerType>(addressType));
        if (address->getType() != addressType) {
            address = builder.CreateBitCast(address, addressType, "owned.address.cast");
        }
        if (!capacity) {
            capacity = llvm::ConstantInt::get(capacityType, 0);
        } else if (capacity->getType() != capacityType) {
            capacity = builder.CreateIntCast(capacity, capacityType, false, "owned.capacity.cast");
        }

        llvm::Value* owner = llvm::PoisonValue::get(nullableType);
        owner = builder.CreateInsertValue(owner, address, 0);
        owner = builder.CreateInsertValue(owner, hasValue ? capacity : llvm::ConstantInt::get(capacityType, 0), 1);
        owner = builder.CreateInsertValue(owner, builder.CreateGlobalString(reason), 2);
        return owner;
    }

    if (!innerValue) {
        innerValue = llvm::Constant::getNullValue(structType->getElementType(1));
    }

    llvm::Value* value = llvm::PoisonValue::get(nullableType);
    value = builder.CreateInsertValue(value, builder.getInt1(hasValue), 0);
    value = builder.CreateInsertValue(value, innerValue, 1);

    if (structType->getNumElements() > 2) {
        llvm::Value* reasonVal = builder.CreateGlobalString(reason);
        value = builder.CreateInsertValue(value, reasonVal, 2);
    }

    if (structType->getNumElements() > 3) {
        if (!capacity) {
            capacity = llvm::Constant::getNullValue(structType->getElementType(3));
        }
        value = builder.CreateInsertValue(value, capacity, 3);
    }

    return value;
}

llvm::StructType* CodeGenerator::getExternalNullableLLVMType(const std::string& typeName) {
    llvm::Type* valueType = (typeName == "bool" || typeName == "boolean")
                                ? builder.getInt8Ty()
                                : isOwnedPointerTypeName(typeName) ? builder.getPtrTy() : getLLVMType(typeName);
    std::vector<llvm::Type*> fields = {builder.getInt8Ty(), valueType, builder.getPtrTy()};
    if (isOwnedPointerTypeName(typeName)) {
        fields.push_back(module->getDataLayout().getIntPtrType(context));
    }
    return llvm::StructType::get(context, fields);
}

llvm::Value* CodeGenerator::marshalExternalNullable(const std::string& typeName, llvm::Value* nullableValue) {
    llvm::StructType* externalType = getExternalNullableLLVMType(typeName);
    const bool isOwnedPointer = isOwnedPointerLLVMType(nullableValue->getType());
    llvm::Value* hasValue = getNullableHasValue(nullableValue);
    llvm::Value* innerValue = getNullablePayload(nullableValue);
    llvm::Value* reason = builder.CreateExtractValue(nullableValue, 2, "external_reason");
    llvm::Value* size = nullptr;
    if (isOwnedPointer) {
        llvm::Type* externalCapacityType = externalType->getElementType(3);
        size = builder.CreateExtractValue(nullableValue, 1, "external_capacity");
        if (size->getType() != externalCapacityType) {
            size = builder.CreateIntCast(size, externalCapacityType, false, "external_capacity_cast");
        }
        llvm::Value* noValueCapacity = llvm::ConstantInt::get(externalCapacityType, 0);
        size = builder.CreateSelect(hasValue, size, noValueCapacity, "external_normalized_capacity");
    }

    hasValue = builder.CreateZExt(hasValue, builder.getInt8Ty(), "external_has_value_byte");
    llvm::Type* externalValueType = externalType->getElementType(1);
    if (innerValue->getType() != externalValueType) {
        if (innerValue->getType()->isIntegerTy() && externalValueType->isIntegerTy()) {
            innerValue = builder.CreateIntCast(innerValue, externalValueType, true, "external_value_cast");
        }
    }

    llvm::Value* externalValue = llvm::UndefValue::get(externalType);
    externalValue = builder.CreateInsertValue(externalValue, hasValue, 0);
    externalValue = builder.CreateInsertValue(externalValue, innerValue, 1);
    externalValue = builder.CreateInsertValue(externalValue, reason, 2);
    if (isOwnedPointer) {
        externalValue = builder.CreateInsertValue(externalValue, size, 3);
    }
    return externalValue;
}

llvm::Value* CodeGenerator::unmarshalExternalNullable(const std::string& typeName, llvm::Value* externalValue) {
    llvm::Value* hasValueByte = builder.CreateExtractValue(externalValue, 0, "external_has_value");
    llvm::Value* hasValue = builder.CreateICmpNE(hasValueByte, builder.getInt8(0), "external_has_value_bool");
    llvm::Value* innerValue = builder.CreateExtractValue(externalValue, 1, "external_value");
    llvm::Value* reason = builder.CreateExtractValue(externalValue, 2, "external_reason");

    if (isOwnedPointerTypeName(typeName)) {
        llvm::Value* size = builder.CreateExtractValue(externalValue, 3, "external_capacity");
        llvm::Type* ownerType = getLLVMType(typeName, true);
        llvm::StructType* ownerStruct = llvm::cast<llvm::StructType>(ownerType);
        llvm::Type* capacityType = ownerStruct->getElementType(1);
        if (size->getType() != capacityType) {
            size = builder.CreateIntCast(size, capacityType, false, "external_capacity_cast");
        }
        llvm::Value* emptyAddress = llvm::ConstantPointerNull::get(builder.getPtrTy());
        llvm::Value* hasAddress = builder.CreateAnd(
            hasValue, builder.CreateIsNotNull(innerValue, "external_owner_present"), "external_owner_has_value");
        llvm::Value* address = builder.CreateSelect(hasAddress, innerValue, emptyAddress, "external_owner_address");
        llvm::Value* capacity = builder.CreateSelect(
            hasAddress, size, llvm::ConstantInt::get(capacityType, 0), "external_owner_capacity");
        llvm::Value* nullReason = llvm::ConstantPointerNull::get(builder.getPtrTy());
        llvm::Value* reasonIsNull = builder.CreateICmpEQ(reason, nullReason, "external_reason_is_null");
        reason = builder.CreateSelect(reasonIsNull, builder.CreateGlobalString(""), reason,
                                      "external_reason_default");
        llvm::Value* owner = llvm::PoisonValue::get(ownerType);
        owner = builder.CreateInsertValue(owner, address, 0);
        owner = builder.CreateInsertValue(owner, capacity, 1);
        owner = builder.CreateInsertValue(owner, reason, 2);
        return owner;
    }

    if (typeName == "bool" || typeName == "boolean") {
        innerValue = builder.CreateICmpNE(innerValue, builder.getInt8(0), "external_bool_value");
    }

    llvm::Value* nullReason = llvm::ConstantPointerNull::get(builder.getPtrTy());
    llvm::Value* reasonIsNull = builder.CreateICmpEQ(reason, nullReason, "external_reason_is_null");
    reason = builder.CreateSelect(reasonIsNull, builder.CreateGlobalString(""), reason, "external_reason_default");

    llvm::Type* nullableType = getLLVMType(typeName, true);
    llvm::Value* nullable = llvm::UndefValue::get(nullableType);
    nullable = builder.CreateInsertValue(nullable, hasValue, 0);
    nullable = builder.CreateInsertValue(nullable, innerValue, 1);
    nullable = builder.CreateInsertValue(nullable, reason, 2);
    return nullable;
}

void CodeGenerator::emitBoundsCheck(llvm::Value* index, llvm::Value* length) {
    auto check = module->getOrInsertFunction(
        "glue_check_bounds",
        llvm::FunctionType::get(builder.getVoidTy(),
                                {builder.getInt64Ty(), builder.getInt64Ty()}, false));

    auto* i64 = builder.getInt64Ty();
    llvm::Value* index64 = builder.CreateIntCast(index, i64, true, "bounds.index");
    llvm::Value* length64 = builder.CreateIntCast(length, i64, false, "bounds.length");
    builder.CreateCall(check, {index64, length64});
}

void CodeGenerator::emitAbortar(std::string msg) {
    emitOwnedPointerCleanup(functionScopeDepth);
    auto abortType = llvm::FunctionType::get(
        builder.getVoidTy(), {builder.getPtrTy()}, false);
    llvm::FunctionCallee abortFunc = module->getOrInsertFunction("glue_abortar", abortType);
    llvm::Value *errorMessage = builder.CreateGlobalString(msg);
    builder.CreateCall(abortFunc, {errorMessage});

}

void CodeGenerator::emitDivisionByZeroCheck(llvm::Value *divisor) {
    auto checkDivFunc = module->getOrInsertFunction(
        "glue_check_division_by_zero",
        llvm::FunctionType::get(builder.getVoidTy(), {divisor->getType()}, false));
    builder.CreateCall(checkDivFunc, {divisor});
}

llvm::Value *CodeGenerator::toBool(llvm::Value *val) {
    if (!val) return nullptr;
    llvm::Type *ty = val->getType();

    if (ty->isIntegerTy(1)) {
        return val;
    }
    if (ty->isStructTy()) {
        return getNullableHasValue(val);
    }
    if (ty->isFloatingPointTy()) {
        return builder.CreateFCmpONE(val, llvm::ConstantFP::get(ty, 0.0), "tobool");
    }
    if (ty->isIntegerTy()) {
        return builder.CreateICmpNE(val, llvm::ConstantInt::get(ty, 0), "tobool");
    }
    if (ty->isPointerTy()) {
        return builder.CreateIsNotNull(val, "tobool");
    }
    return val;
}

NodeType CodeGenerator::getNodeType(const std::string &typeName) {
    if (typeName == "byte") return NodeType::NUMBER_BYTE;
    if (typeName == "small") return NodeType::NUMBER_SMALL;
    if (typeName == "int") return NodeType::NUMBER;
    if (typeName == "long") return NodeType::NUMBER_LONG;
    if (typeName == "float") return NodeType::NUMBER_FLOAT;
    if (typeName == "double") return NodeType::NUMBER_DOUBLE;
    if (typeName == "bool" || typeName == "boolean") return NodeType::BOOLEAN;
    if (typeName == "string") return NodeType::TOKEN_STRING;
    if (isSupportedPointerTypeName(typeName)) return NodeType::POINTER;
    return NodeType::BOND;
}


void CodeGenerator::visitParameters(const ASTNode *paramsNode, llvm::Function *func) {
    size_t idx = 0;
    for (auto &arg: func->args()) {
        const auto &param = paramsNode->children[idx++];
        std::string pName = param->children[0]->value;
        std::string pType = param->children[1]->value;
        bool isNullable = false;
        if (!pType.empty() && pType.back() == '?') {
            isNullable = true;
            pType.pop_back();
        }

        arg.setName(pName);

        llvm::Type *argLLVMType = getLLVMType(pType, isNullable);
        llvm::AllocaInst *allocaInst = createEntryAlloca(func, builder, argLLVMType, pName);
        builder.CreateStore(&arg, allocaInst);

        const bool isOwnedPtr = isOwnedPointerTypeName(pType);
        namedValuesStack.back()[pName] = {allocaInst, getNodeType(pType), isNullable || isOwnedPtr, isOwnedPtr};
    }
}

void CodeGenerator::visitArrayElementAssignment(const ASTNode *target, const ASTNode *value) {
    const ASTNode *arrayNode = target->children[0].get();
    const ASTNode *indexNode = target->children[1].get();

    std::string arrayName = arrayNode->value;
    namedValuesStruct *var = lookupNamedValue(arrayName);
    if (!var) {
        expect("Compile Error: array '" + arrayName + "' not found");
        return;
    }

    llvm::Value *indexVal = visitExpression(indexNode);
    if (!indexVal) return;

    llvm::Type *allocType = var->pointer->getAllocatedType();
    llvm::Value *gepPtr = nullptr;
    llvm::Type *elementType = nullptr;
    if (allocType->isArrayTy()) {
        auto *arrayType = llvm::cast<llvm::ArrayType>(allocType);
        emitBoundsCheck(indexVal, builder.getInt64(arrayType->getNumElements()));
        elementType = arrayType->getElementType();
        gepPtr = builder.CreateGEP(allocType, var->pointer, {builder.getInt32(0), indexVal}, "arr.gep");
    } else {
        const std::string pointerType = arrayNode->resolvedTypeName;
        if (!isPointerTypeName(pointerType) && !isOwnedPointerTypeName(pointerType)) {
            expect("Compile Error: indexed value is not an array or pointer");
            return;
        }
        elementType = getLLVMType(pointerElementTypeName(pointerType));
        llvm::Value *pointerValue = builder.CreateLoad(allocType, var->pointer, arrayName + ".data");
        if (isOwnedPointerTypeName(pointerType)) {
            llvm::Value *capacity = builder.CreateExtractValue(pointerValue, 1, "owner.capacity");
            emitBoundsCheck(indexVal, capacity);
        }
        llvm::Value *basePointer = getNullablePayload(pointerValue);
        gepPtr = builder.CreateGEP(elementType, basePointer, indexVal, "ptr.arr.gep");
    }

    llvm::Value *val = visitExpression(value);
    if (!val) return;

    if (val->getType()->isStructTy()) {
        val = builder.CreateExtractValue(val, 1, "unboxed_val");
    }

    if (val->getType() != elementType && val->getType()->isIntegerTy() && elementType->isIntegerTy()) {
        val = builder.CreateIntCast(val, elementType, true, "array.value.cast");
    }
    builder.CreateStore(val, gepPtr);
}

void CodeGenerator::visitAssigmentNuloVariables(namedValuesStruct *var, const ASTNode *value) {
    llvm::Type *varType = var->pointer->getAllocatedType();

    if (value->type == NodeType::NULO) {
        llvm::Value *nullVal = makeNullableValue(varType, false, nullptr);
        builder.CreateStore(nullVal, var->pointer);
        return;
    }

    llvm::Value *val = visitExpression(value);

    if (val->getType()->isStructTy()) {
        builder.CreateStore(val, var->pointer);
        return;
    }

    if (var->nodeType == NodeType::NUMBER_BYTE) {
        llvm::Type *tinyTy = builder.getInt8Ty();
        if (val->getType()->isFloatingPointTy()) {
            val = builder.CreateFPToSI(val, tinyTy, "casttiny");
        } else if (val->getType()->isIntegerTy() && !val->getType()->isIntegerTy(8)) {
            val = builder.CreateTrunc(val, tinyTy, "casttiny");
        }
    } else if (var->nodeType == NodeType::NUMBER_SMALL) {
        llvm::Type *smallTy = builder.getInt16Ty();
        if (val->getType()->isFloatingPointTy()) {
            val = builder.CreateFPToSI(val, smallTy, "castsmall");
        } else if (val->getType()->isIntegerTy() && !val->getType()->isIntegerTy(16)) {
            if (val->getType()->isIntegerTy(1)) {
                val = builder.CreateZExt(val, smallTy, "castsmall");
            } else {
                val = builder.CreateTrunc(val, smallTy, "castsmall");
            }
        }
    } else if (var->nodeType == NodeType::NUMBER) {
        if (val->getType()->isFloatingPointTy()) {
            val = builder.CreateFPToSI(val, builder.getInt32Ty(), "castit");
        } else if (val->getType()->isIntegerTy() && !val->getType()->isIntegerTy(32)) {
            if (val->getType()->isIntegerTy(1)) {
                val = builder.CreateZExt(val, builder.getInt32Ty(), "castit");
            } else if (val->getType()->getIntegerBitWidth() < 32) {
                val = builder.CreateSExt(val, builder.getInt32Ty(), "castit");
            } else {
                val = builder.CreateTrunc(val, builder.getInt32Ty(), "castit");
            }
        }
    } else if (var->nodeType == NodeType::NUMBER_LONG) {
        llvm::Type *longTy = builder.getInt64Ty();
        if (val->getType()->isFloatingPointTy()) {
            val = builder.CreateFPToSI(val, longTy, "castlong");
        } else if (val->getType()->isIntegerTy() && !val->getType()->isIntegerTy(64)) {
            val = builder.CreateSExt(val, longTy, "castlong");
        }
    } else if (var->nodeType == NodeType::NUMBER_DOUBLE) {
        if (!val->getType()->isDoubleTy()) {
            if (val->getType()->isFloatingPointTy()) {
                val = builder.CreateFPExt(val, builder.getDoubleTy(), "castd");
            } else {
                val = builder.CreateSIToFP(val, builder.getDoubleTy(), "castd");
            }
        }
    } else if (var->nodeType == NodeType::NUMBER_FLOAT) {
        if (!val->getType()->isFloatTy()) {
            if (val->getType()->isFloatingPointTy()) {
                val = builder.CreateFPTrunc(val, builder.getFloatTy(), "castf");
            } else {
                val = builder.CreateSIToFP(val, builder.getFloatTy(), "castf");
            }
        }
    } else if (var->nodeType == NodeType::BOOLEAN) {
        if (!val->getType()->isIntegerTy(1)) {
            val = builder.CreateIsNotNull(val, "boolcast");
        }
    }

    llvm::Value *structVal = makeNullableValue(varType, true, val);
    builder.CreateStore(structVal, var->pointer);
}

void CodeGenerator::visitAssigmentVariables(namedValuesStruct *var, llvm::Value *val) {
    if (var->nodeType == NodeType::NUMBER_BYTE) {
        llvm::Type *tinyTy = builder.getInt8Ty();
        if (val->getType()->isFloatingPointTy()) {
            val = builder.CreateFPToSI(val, tinyTy, "casttiny");
        } else if (val->getType()->isIntegerTy() && !val->getType()->isIntegerTy(8)) {
            val = builder.CreateTrunc(val, tinyTy, "casttiny");
        }
    } else if (var->nodeType == NodeType::NUMBER_SMALL) {
        llvm::Type *smallTy = builder.getInt16Ty();
        if (val->getType()->isFloatingPointTy()) {
            val = builder.CreateFPToSI(val, smallTy, "castsmall");
        } else if (val->getType()->isIntegerTy() && !val->getType()->isIntegerTy(16)) {
            if (val->getType()->isIntegerTy(1)) {
                val = builder.CreateZExt(val, smallTy, "castsmall");
            } else {
                val = builder.CreateTrunc(val, smallTy, "castsmall");
            }
        }
    } else if (var->nodeType == NodeType::NUMBER) {
        if (val->getType()->isFloatingPointTy()) {
            val = builder.CreateFPToSI(val, builder.getInt32Ty(), "castit");
        } else if (val->getType()->isIntegerTy() && !val->getType()->isIntegerTy(32)) {
            if (val->getType()->isIntegerTy(1)) {
                val = builder.CreateZExt(val, builder.getInt32Ty(), "castit");
            } else if (val->getType()->getIntegerBitWidth() < 32) {
                val = builder.CreateSExt(val, builder.getInt32Ty(), "castit");
            } else {
                val = builder.CreateTrunc(val, builder.getInt32Ty(), "castit");
            }
        }
    } else if (var->nodeType == NodeType::NUMBER_LONG) {
        llvm::Type *longTy = builder.getInt64Ty();
        if (val->getType()->isFloatingPointTy()) {
            val = builder.CreateFPToSI(val, longTy, "castlong");
        } else if (val->getType()->isIntegerTy() && !val->getType()->isIntegerTy(64)) {
            val = builder.CreateSExt(val, longTy, "castlong");
        }
    } else if (var->nodeType == NodeType::NUMBER_DOUBLE) {
        if (!val->getType()->isDoubleTy()) {
            if (val->getType()->isFloatingPointTy()) {
                val = builder.CreateFPExt(val, builder.getDoubleTy(), "castd");
            } else {
                val = builder.CreateSIToFP(val, builder.getDoubleTy(), "castd");
            }
        }
    } else if (var->nodeType == NodeType::NUMBER_FLOAT) {
        if (!val->getType()->isFloatTy()) {
            if (val->getType()->isFloatingPointTy()) {
                val = builder.CreateFPTrunc(val, builder.getFloatTy(), "castf");
            } else {
                val = builder.CreateSIToFP(val, builder.getFloatTy(), "castf");
            }
        }
    } else if (var->nodeType == NodeType::BOOLEAN) {
        if (!val->getType()->isIntegerTy(1)) {
            val = builder.CreateIsNotNull(val, "boolcast");
        }
    }
}

void CodeGenerator::visitDeclarationNuloVariables(llvm::Value *rawVal, std::string typeName, llvm::AllocaInst* allocaInst,
                                                  llvm::Type *varType) {
    if (rawVal->getType()->isStructTy()) {
        builder.CreateStore(rawVal, allocaInst);
    } else {
        if (typeName == "int" && rawVal->getType()->isFloatingPointTy()) {
            rawVal = builder.CreateFPToSI(rawVal, builder.getInt32Ty(), "castit");
        } else if (typeName == "small") {
            llvm::Type *smallTy = builder.getInt16Ty();
            if (rawVal->getType()->isFloatingPointTy()) {
                rawVal = builder.CreateFPToSI(rawVal, smallTy, "castsmall");
            } else if (rawVal->getType()->isIntegerTy(32)) {
                rawVal = builder.CreateTrunc(rawVal, smallTy, "castsmall");
            }
        } else if (typeName == "byte") {
            llvm::Type *tinyTy = builder.getInt8Ty();
            if (rawVal->getType()->isFloatingPointTy()) {
                rawVal = builder.CreateFPToSI(rawVal, tinyTy, "casttiny");
            } else if (rawVal->getType()->isIntegerTy(32)) {
                rawVal = builder.CreateTrunc(rawVal, tinyTy, "casttiny");
            }
        } else if (typeName == "long") {
            llvm::Type *longTy = builder.getInt64Ty();
            if (rawVal->getType()->isFloatingPointTy()) {
                rawVal = builder.CreateFPToSI(rawVal, longTy, "castlong");
            } else if (rawVal->getType()->isIntegerTy(32)) {
                rawVal = builder.CreateSExt(rawVal, longTy, "castlong");
            }
        } else if (typeName == "double" && !rawVal->getType()->isDoubleTy()) {
            if (rawVal->getType()->isFloatingPointTy()) {
                rawVal = builder.CreateFPExt(rawVal, builder.getDoubleTy(), "castd");
            } else {
                rawVal = builder.CreateSIToFP(rawVal, builder.getDoubleTy(), "castd");
            }
        } else if (typeName == "float" && !rawVal->getType()->isFloatTy()) {
            if (rawVal->getType()->isFloatingPointTy()) {
                rawVal = builder.CreateFPTrunc(rawVal, builder.getFloatTy(), "castf");
            } else {
                rawVal = builder.CreateSIToFP(rawVal, builder.getFloatTy(), "castf");
            }
        } else if ((typeName == "bool" || typeName == "boolean") && !rawVal->getType()->isIntegerTy(1)) {
            rawVal = builder.CreateIsNotNull(rawVal, "boolcast");
        }

        llvm::Value *structVal = makeNullableValue(varType, true, rawVal);
        builder.CreateStore(structVal, allocaInst);
    }
}

void CodeGenerator::indentifierArgumentShout(namedValuesStruct *var, llvm::FunctionCallee printfFunc) {
    if (var) {
        llvm::Type *allocType = var->pointer->getAllocatedType();
        if (allocType->isArrayTy()) {
            llvm::Value *fmtBraceOpen = builder.CreateGlobalString("{");
            builder.CreateCall(printfFunc, {fmtBraceOpen});

            llvm::ArrayType *arrayType = llvm::cast<llvm::ArrayType>(allocType);
            llvm::Type *elementType = arrayType->getElementType();
            uint64_t count = arrayType->getNumElements();

            for (uint64_t j = 0; j < count; ++j) {
                llvm::Value *gepPtr = builder.CreateGEP(allocType, var->pointer,
                                                        {builder.getInt32(0), builder.getInt32(j)}, "shout.arr.gep");
                llvm::Value *elemVal = builder.CreateLoad(elementType, gepPtr, "shout.arr.elem");


                if (elementType->isIntegerTy(1)) {
                    llvm::Value *extVal = builder.CreateZExt(elemVal, builder.getInt32Ty(), "shout_bool");
                    llvm::Value *fmtBool = builder.CreateGlobalString("%d");
                    builder.CreateCall(printfFunc, {fmtBool, extVal});
                } else if (elementType->isIntegerTy(64)) {
                    llvm::Value *fmtLong = builder.CreateGlobalString("%lld");
                    builder.CreateCall(printfFunc, {fmtLong, elemVal});
                } else if (elementType->isIntegerTy()) {
                    llvm::Value *printVal = elemVal;
                    if (elementType->isIntegerTy(8) || elementType->isIntegerTy(16)) {
                        printVal = builder.CreateSExt(elemVal, builder.getInt32Ty(), "shout_ext");
                    }
                    llvm::Value *fmtInt = builder.CreateGlobalString("%d");
                    builder.CreateCall(printfFunc, {fmtInt, printVal});
                } else if (elementType->isDoubleTy()) {
                    llvm::Value *fmtDbl = builder.CreateGlobalString("%.17g");
                    builder.CreateCall(printfFunc, {fmtDbl, elemVal});
                } else if (elementType->isFloatTy()) {
                    llvm::Value *extF = builder.CreateFPExt(elemVal, builder.getDoubleTy(), "shout_float");
                    llvm::Value *fmtFlt = builder.CreateGlobalString("%.7g");
                    builder.CreateCall(printfFunc, {fmtFlt, extF});
                } else if (elementType->isPointerTy()) {
                    llvm::Value *fmtStr = builder.CreateGlobalString("%s");
                    builder.CreateCall(printfFunc, {fmtStr, elemVal});
                }

                if (j < count - 1) {
                    llvm::Value *fmtComma = builder.CreateGlobalString(", ");
                    builder.CreateCall(printfFunc, {fmtComma});
                }
            }
            llvm::Value *fmtBraceClose = builder.CreateGlobalString("}\n");
            builder.CreateCall(printfFunc, {fmtBraceClose});
        }
    }
}

void CodeGenerator::nuloValuesShout(llvm::Value *val, llvm::FunctionCallee printfFunc, llvm::Value *fmtNuloShared) {
    llvm::Value *hasVal = builder.CreateExtractValue(val, 0, "has_val");
    llvm::Value *innerVal = builder.CreateExtractValue(val, 1, "inner_val");

    llvm::Function *func = builder.GetInsertBlock()->getParent();
    llvm::BasicBlock *valBB = llvm::BasicBlock::Create(context, "shout.val", func);
    llvm::BasicBlock *nuloBB = llvm::BasicBlock::Create(context, "shout.nulo", func);
    llvm::BasicBlock *mergeBB = llvm::BasicBlock::Create(context, "shout.merge", func);

    builder.CreateCondBr(hasVal, valBB, nuloBB);

    builder.SetInsertPoint(valBB);
    std::string innerFmt;
    llvm::Value *printVal = innerVal;

    if (innerVal->getType()->isFloatTy()) {
        innerFmt = "%.7g";
        printVal = builder.CreateFPExt(innerVal, builder.getDoubleTy(), "float_promoted");
    } else if (innerVal->getType()->isDoubleTy()) {
        innerFmt = "%.17g";
    } else if (innerVal->getType()->isIntegerTy(1)) {
        innerFmt = "%d";
        printVal = builder.CreateZExt(innerVal, builder.getInt32Ty(), "bool_promoted");
    } else if (innerVal->getType()->isIntegerTy(64)) {
        innerFmt = "%lld";
    } else if (innerVal->getType()->isIntegerTy()) {
        innerFmt = "%d";
        if (innerVal->getType()->isIntegerTy(8) || innerVal->getType()->isIntegerTy(16)) {
            printVal = builder.CreateSExt(innerVal, builder.getInt32Ty(), "shout_ext");
        }
    } else if (innerVal->getType()->isPointerTy()) {
        innerFmt = "%s\n";
    }

    llvm::Value *fmtVal = builder.CreateGlobalString(innerFmt);
    builder.CreateCall(printfFunc, {fmtVal, printVal});
    builder.CreateBr(mergeBB);

    builder.SetInsertPoint(nuloBB);
    builder.CreateCall(printfFunc, {fmtNuloShared});
    builder.CreateBr(mergeBB);

    builder.SetInsertPoint(mergeBB);
}

llvm::Value *CodeGenerator::binaryExpressionSino(const ASTNode *node) {
    const ASTNode *leftNode = node->children[0].get();
    const ASTNode *rightNode = node->children[1].get();

    llvm::Value *leftVal = visitExpression(leftNode);
    if (!leftVal) return nullptr;

    if (!leftVal->getType()->isStructTy() && !leftVal->getType()->isPointerTy()) {
        return leftVal;
    }

    llvm::Value *hasVal = nullptr;
    if (leftVal->getType()->isStructTy()) {
        hasVal = builder.CreateExtractValue(leftVal, 0, "has_val");
    } else if (leftVal->getType()->isPointerTy()) {
        llvm::Value *nullPtr = llvm::ConstantPointerNull::get(builder.getPtrTy());
        hasVal = builder.CreateICmpNE(leftVal, nullPtr, "not_null");
    }

    llvm::Function *func = builder.GetInsertBlock()->getParent();
    llvm::BasicBlock *thenBB = llvm::BasicBlock::Create(context, "sino.then", func);
    llvm::BasicBlock *elseBB = llvm::BasicBlock::Create(context, "sino.else", func);
    llvm::BasicBlock *mergeBB = llvm::BasicBlock::Create(context, "sino.merge", func);

    builder.CreateCondBr(hasVal, thenBB, elseBB);

    builder.SetInsertPoint(thenBB);
    llvm::Value *thenUnboxed = leftVal;
    if (leftVal->getType()->isStructTy()) {
        thenUnboxed = builder.CreateExtractValue(leftVal, 1, "unboxed_left");
    }
    builder.CreateBr(mergeBB);
    thenBB = builder.GetInsertBlock();

    builder.SetInsertPoint(elseBB);
    llvm::Value *rightVal = visitExpression(rightNode);
    builder.CreateBr(mergeBB);
    elseBB = builder.GetInsertBlock();

    builder.SetInsertPoint(mergeBB);


    if (rightVal->getType()->isStructTy()) {
        llvm::Value *thenVal = leftVal;
        if (!thenVal->getType()->isStructTy()) {
            auto currentIP = builder.saveIP();

            builder.SetInsertPoint(&thenBB->back());
            llvm::Value *boxed = makeNullableValue(rightVal->getType(), true, thenVal);
            thenVal = boxed;
            builder.restoreIP(currentIP);
        }

        llvm::PHINode *phi = builder.CreatePHI(rightVal->getType(), 2, "sino.res");
        phi->addIncoming(thenVal, thenBB);
        phi->addIncoming(rightVal, elseBB);
        return phi;
    }


    llvm::PHINode *phi = builder.CreatePHI(rightVal->getType(), 2, "sino.res");
    phi->addIncoming(thenUnboxed, thenBB);
    phi->addIncoming(rightVal, elseBB);
    return phi;
}

llvm::Value *CodeGenerator::binaryExpressionComparison(const ASTNode *node) {
    const ASTNode *leftNode = node->children[0].get();
    const ASTNode *rightNode = node->children[1].get();

    if (node->value == "==" || node->value == "!=") {
        bool isRightNulo = rightNode->type == NodeType::NULO;
        bool isLeftNulo = leftNode->type == NodeType::NULO;

        if (isRightNulo || isLeftNulo) {
            const ASTNode *targetNode = isRightNulo ? leftNode : rightNode;
            llvm::Value *structVal = visitExpression(targetNode);
            if (structVal && structVal->getType()->isStructTy()) {
                llvm::Value *hasVal = getNullableHasValue(structVal);
                return (node->value == "!=") ? hasVal : builder.CreateNot(hasVal, "is_nulo");
            }
        }
    }

    llvm::Value *leftValue = visitExpression(leftNode);
    llvm::Value *rightValue = visitExpression(rightNode);
    if (!leftValue || !rightValue) return nullptr;

    if (leftValue->getType()->isPointerTy() || rightValue->getType()->isPointerTy()) {
        if (!leftValue->getType()->isPointerTy() || !rightValue->getType()->isPointerTy()) return nullptr;
        return node->value == "=="
                   ? builder.CreateICmpEQ(leftValue, rightValue, "ptr.cmptmp")
                   : builder.CreateICmpNE(leftValue, rightValue, "ptr.cmptmp");
    }

    if (node->value == "==" || node->value == "!=") {
        bool isLeftBool = leftValue->getType()->isIntegerTy(1);
        bool isRightBool = rightValue->getType()->isIntegerTy(1);

        if (isLeftBool || isRightBool) {
            llvm::Value *boolLeft = toBool(leftValue);
            llvm::Value *boolRight = toBool(rightValue);
            return (node->value == "==")
                       ? builder.CreateICmpEQ(boolLeft, boolRight, "cmptmp")
                       : builder.CreateICmpNE(boolLeft, boolRight, "cmptmp");
        }
    }

    if (leftValue->getType()->isStructTy()) {
        leftValue = getNullablePayload(leftValue);
    }
    if (rightValue->getType()->isStructTy()) {
        rightValue = getNullablePayload(rightValue);
    }

    bool isLeftFloatingPoint = leftValue->getType()->isFloatingPointTy();
    bool isRightFloatingPoint = rightValue->getType()->isFloatingPointTy();

    if (!isLeftFloatingPoint && !isRightFloatingPoint &&
        leftValue->getType()->isIntegerTy() && rightValue->getType()->isIntegerTy()) {
        unsigned leftBits = leftValue->getType()->getIntegerBitWidth();
        unsigned rightBits = rightValue->getType()->getIntegerBitWidth();

        if (leftBits != rightBits) {
            if (leftBits < rightBits) {
                if (leftBits == 1) {
                    leftValue = builder.CreateZExt(leftValue, rightValue->getType(), "promotel");
                } else {
                    leftValue = builder.CreateSExt(leftValue, rightValue->getType(), "promotel");
                }
            } else if (rightBits == 1) {
                rightValue = builder.CreateZExt(rightValue, leftValue->getType(), "promoter");
            } else {
                rightValue = builder.CreateSExt(rightValue, leftValue->getType(), "promoter");
            }
        }
    }

    if (isLeftFloatingPoint && !isRightFloatingPoint) {
        rightValue = builder.CreateSIToFP(rightValue, leftValue->getType(), "promoter");
    } else if (!isLeftFloatingPoint && isRightFloatingPoint) {
        leftValue = builder.CreateSIToFP(leftValue, rightValue->getType(), "promotel");
    } else if (isLeftFloatingPoint && isRightFloatingPoint) {
        if (leftValue->getType()->isDoubleTy() && rightValue->getType()->isFloatTy()) {
            rightValue = builder.CreateFPExt(rightValue, builder.getDoubleTy(), "promoter");
        } else if (leftValue->getType()->isFloatTy() && rightValue->getType()->isDoubleTy()) {
            leftValue = builder.CreateFPExt(leftValue, builder.getDoubleTy(), "promotel");
        }
    }

    bool isFloatingPoint = leftValue->getType()->isFloatingPointTy() ||
                           rightValue->getType()->isFloatingPointTy();

    if (node->value == "==") {
        return isFloatingPoint ? builder.CreateFCmpOEQ(leftValue, rightValue, "cmptmp")
                               : builder.CreateICmpEQ(leftValue, rightValue, "cmptmp");
    }
    if (node->value == "!=") {
        return isFloatingPoint ? builder.CreateFCmpONE(leftValue, rightValue, "cmptmp")
                               : builder.CreateICmpNE(leftValue, rightValue, "cmptmp");
    }
    if (node->value == "<") {
        return isFloatingPoint ? builder.CreateFCmpOLT(leftValue, rightValue, "cmptmp")
                               : builder.CreateICmpSLT(leftValue, rightValue, "cmptmp");
    }
    if (node->value == ">") {
        return isFloatingPoint ? builder.CreateFCmpOGT(leftValue, rightValue, "cmptmp")
                               : builder.CreateICmpSGT(leftValue, rightValue, "cmptmp");
    }
    if (node->value == "<=") {
        return isFloatingPoint ? builder.CreateFCmpOLE(leftValue, rightValue, "cmptmp")
                               : builder.CreateICmpSLE(leftValue, rightValue, "cmptmp");
    }
    if (node->value == ">=") {
        return isFloatingPoint ? builder.CreateFCmpOGE(leftValue, rightValue, "cmptmp")
                               : builder.CreateICmpSGE(leftValue, rightValue, "cmptmp");
    }

    return nullptr;
}
