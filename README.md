# BYV Native (Minecraft Bedrock 26.71 · LeviLauncher Android)

مود **Native C++20** لـ **LeviLauncher** على ماين كرافت بيدروك **26.71** (`arm64-v8a`) يحوّل البلوكات الملصوقة إلى **مركبات كتل متحركة بفيزياء حقيقية (Rigid-Body Contraption)** بدل تحويلها إلى `Entity` عادي.

## المزايا الحالية (الإصدار `0.2.0`)
- **ربط مباشر مع محرك Minecraft Bedrock 26.71** عبر `pl::memory::resolveSignatures` و`pl::memory::HookHandle` وتبديل vtable آمن (`PT_GNU_RELRO`) لـ `ClientInstance::update`.
- **وضع اللصق (Glue Mode):** اضغط على أي بلوكة لتجميع البلوكات المتلاصقة (`BFS Flood-Fill`) مع حد أقصى قابل للتخصيص (`maxBlocks`).
- **فيزياء حقيقية وتصادم ضد العالم:** يعتمد على `byv_physics.hpp` (كتلة، عزم قصور ذاتي، دوران quaternion، جاذبية، احتكاك، تثبيت توازن) مع تصادم حي ضد `BlockSource::isSolidBlockingBlock`.
- **عرض ثلاثي الأبعاد حي داخل العالم:** عبر `RenderLevel` و`Tessellator` يعرض حدود البلوكات الملصوقة قبل التشغيل، وكل البلوكات متحركة ومدوّرة بعد التشغيل (`GO/STOP`) مع سهم يوضح اتجاه الأمام.
- **أزرار لمس داخل قائمة مودات LeviLauncher:** `GLUE`, `GO/STOP`, `ID`, `CLR`, `FWD`, `BACK`, `LEFT`, `RIGHT`, `LIFT`.
- **وضع فحص المعرّفات (ID Inspector) للربط مع إضافة *Build your Vehicle* بدون رفع الملف:** فعّل زر `ID` ثم اضغط على أداة الـ Glue أو المقعد أو الكيان، وسيطبع المود المعرّف الدقيق في الشات (Actionbar) وفي الملف `data/inspector.log` لتضعه في `config.json` (`glueItemId`, `seatBlockId`, `wheelBlockId`).
- **استبدال بلوكات العالم اختياريًا (`replaceWorldBlocks`):** عند تفعيله (يتطلب cheats)، يرسل المود `/setblock ... air` عند الانطلاق ويعيد وضع البلوكات عند الإيقاف (`PARK`). القيمة الافتراضية `false` للأمان.

## البناء
يبني GitHub Actions تلقائيًا ملفات `.levipack` لـ `arm64-v8a` و`armeabi-v7a` عند الرفع إلى `main` أو إنشاء tag:
- `build-arm64-v8a/byv_native-0.2.0-arm64-v8a.levipack` (الأساسي للهواتف الحديثة).
- `armeabi-v7a`: يبني بدون أخطاء مع تعطيل خطافات ARM64 تلقائيًا.

> **شكر وتوثيق:** توقيعات وإزاحات `26.71` مستندة إلى مشروع [`QYCottage/BedrockTools`](https://github.com/QYCottage/BedrockTools) مفتوح المصدر (رخصة MIT).
