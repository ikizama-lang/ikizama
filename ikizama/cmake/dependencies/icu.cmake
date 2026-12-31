find_package(ICU REQUIRED COMPONENTS uc dt in io i18n data)

add_library(ikizama::dep::icu::uc ALIAS ICU::uc)
add_library(ikizama::dep::icu::dt ALIAS ICU::dt)
add_library(ikizama::dep::icu::in ALIAS ICU::in)
add_library(ikizama::dep::icu::io ALIAS ICU::io)
add_library(ikizama::dep::icu::i18n ALIAS ICU::i18n)
add_library(ikizama::dep::icu::data ALIAS ICU::data)
