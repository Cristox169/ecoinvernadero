# Guía rápida de demostración

## Antes de comenzar

- Android Studio con el proyecto abierto y Gradle sincronizado.
- Emulador o teléfono Android 7.0+.
- Opcional: Node.js para el simulador TCP del invernadero.
- Opcional: proyecto Firebase propio para la sincronización externa.

## 1. Abrir la app

1. Ejecute la configuración `app`.
2. Inicie sesión:
   - Usuario: `admin`
   - Contraseña: `Admin123!`
3. Si falla 3 veces, espere 30 segundos.

## 2. Demostración sin hardware (30 segundos)

1. Pulse **DEMO**.
2. En **CLIMA** observe nivel de agua, luz, ventilación y alarma cada 2 s.
   El estanque simulado baja hasta disparar la alarma y luego se rellena.
3. Vaya a **RIEGO**:
   - **ABRIR VENTILACIÓN** → servo 90°, modo `MANUAL`.
   - **MODO AUTO** → vuelve al control por sensores.
   - **SILENCIAR** / **REACTIVAR SIRENA** controlan la alarma sonora.
4. Mueva los sliders de **nivel mínimo** y **umbral de luz** y pulse **ENVIAR
   UMBRALES** (se envía `TH <nivel%> <luz>`).
5. Abra **REGISTRO** → **VER AUDITORÍA Y CADENA**: debe decir “Cadena de
   auditoría: ÍNTEGRA”.

## 3. Demostración con simulador TCP

En una terminal:

```bash
node tools/simulador_invernadero.js
```

En el emulador:

```bash
adb reverse tcp:8080 tcp:8080
```

En la app:

1. **AJUSTES** → host `127.0.0.1`, puerto `8080`,
   clave `CAMBIA_CLAVE_INVERNADERO_2026` → **GUARDAR CONFIGURACIÓN**.
2. **CLIMA** → **CONECTAR**.
3. Espere `CONECTADO` y la telemetría del invernadero.
4. **RIEGO** → envíe `VENT_OPEN`, `VENT_CLOSE` o `AUTO`.
5. Verifique en la terminal `rx type=CMD hmac=OK` y en la app
   `[ACK] #... confirmado`.
6. Abra **REGISTRO** para ver las tramas y la auditoría.

Para probar la reconexión, detenga el simulador con `Ctrl+C`: la app pasa a
`RECONECTANDO`. Vuelva a iniciarlo y espere a que se recupere.

## 4. Demostración con hardware

1. Cargue `firmware/ecoinvernadero/ecoinvernadero.ino` con su WiFi,
   `FIREBASE_HOST`, `FIREBASE_AUTH`, `DEVICE_KEY` y `ALTURA_ESTANQUE_CM`.
2. Monte el HC-SR04 en la tapa del estanque apuntando al agua y el LDR en la
   zona del cultivo; conecte el servo a la compuerta de ventilación.
3. Abra el monitor serie a 115200 y confirme `READY|EcoInvernadero|v1.0`
   y `WIFI|CONNECTED`.
4. En la app, Ajustes → IP del Wemos, puerto `8080` y la misma `DEVICE_KEY`.
5. Pulse CONECTAR.
6. Tape el sensor o baje el agua para forzar `NIVEL_BAJO` y observe la sirena;
   silénciela con el pulsador D3.

## 5. Firebase (opcional)

1. Cree un proyecto y una Realtime Database.
2. Copie la URL `https://...firebaseio.com` en Ajustes.
3. Si usa token, péguelo en el campo correspondiente.
4. Aplique `firebase/database.rules.json` en la consola de Firebase.
5. Con la app en primer plano, revise `invernadero/telemetria`,
   `invernadero/historial` y `invernadero/eventos`.

## 6. Problemas frecuentes

| Síntoma | Causa probable | Solución |
|---|---|---|
| “Configure la IP del Wemos” | Host vacío | Ajustes → guardar host |
| `RECONECTANDO` permanente | IP/puerto incorrectos o Wemos apagado | Verificar red y puerto 8080 |
| `HMAC inválido` | `DEVICE_KEY` distinta | Igualar la clave en app y firmware |
| No hay telemetría | El Wemos no tiene cliente conectado | Esperar 2 s o reconectar |
| Nivel siempre 0 % | Objeto/sensor mal montado o fuera de rango | Revise `dist` y `ALTURA_ESTANQUE_CM` |
| Firebase no sincroniza | URL vacía, sin HTTPS o sin red | Revisar Ajustes y conexión |
| Login bloqueado | 3 fallos | Esperar 30 s |
| El servo no se mueve | Alimentación insuficiente | Fuente externa y tierra común |
| La sirena no suena | Silenciada (`ALARM_OFF`) o nivel normal | Reactive con `ALARM_ON` |

## 7. Dónde está la evidencia

- Capturas: `docs/capturas/`.
- Cumplimiento de los 14 indicadores: `docs/CUMPLIMIENTO_ESCALA_U3.md`.
- Pruebas: `docs/PRUEBAS.md`.
- Código fuente y ZIP: repositorio y `dist/EcoInvernadero.zip`.
