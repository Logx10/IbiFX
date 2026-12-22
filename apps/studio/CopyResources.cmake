# Copia a interface compilada e as IRs de fábrica para junto do IbiFX Studio.
# Sem apps/web/dist o programa abre e explica como compilar a interface.
if(EXISTS "${SOURCE_DIR}/apps/web/dist/index.html")
    file(REMOVE_RECURSE "${DESTINATION}/web")
    file(COPY "${SOURCE_DIR}/apps/web/dist/" DESTINATION "${DESTINATION}/web")
else()
    message(WARNING "apps/web/dist não existe: rode npm run build em apps/web e compile de novo.")
endif()
file(COPY "${SOURCE_DIR}/irs/Factory" DESTINATION "${DESTINATION}/irs")
