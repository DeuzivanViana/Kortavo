package io.github.deuzivanviana.kortavo.apk

import io.nativeforge.core.export.signing.CertificateGenerator
import io.nativeforge.core.export.signing.DistinguishedName
import io.nativeforge.core.export.signing.Keystores
import io.nativeforge.core.export.signing.SigningKey
import java.util.Base64

/** The key an APK is signed with. Android only updates an app with one signed by the same key. */
object SigningKeys {
    const val KEYSTORE = "KEYSTORE_BASE64"
    const val KEYSTORE_PASSWORD = "KEYSTORE_PASSWORD"
    const val ALIAS = "KEY_ALIAS"
    const val KEY_PASSWORD = "KEY_PASSWORD"

    /** The key in [environment], or null when it holds no keystore. A password of the key itself is optional. */
    fun from(environment: Map<String, String>): SigningKey? {
        fun value(name: String) = environment[name]?.takeIf { it.isNotBlank() }
        fun required(name: String) = requireNotNull(value(name)) { "$KEYSTORE is set, but $name is not" }

        val keystore = value(KEYSTORE) ?: return null
        return Keystores.load(
            // Copying it from a phone can add line breaks and spaces.
            Base64.getDecoder().decode(keystore.filterNot(Char::isWhitespace)),
            required(KEYSTORE_PASSWORD).toCharArray(),
            required(ALIAS),
            value(KEY_PASSWORD)?.toCharArray(),
        )
    }

    /** A key for one build: its APK installs, but does not update another one. */
    fun temporary(): SigningKey = CertificateGenerator.generate(DistinguishedName("Kortavo test build"))
}
