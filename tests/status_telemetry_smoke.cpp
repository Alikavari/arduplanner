#include "StatusTelemetry.h"
#include <QCoreApplication>
#include <QDebug>

#define CHECK(expr) do { if(!(expr)){qCritical()<<"Status assertion failed at line"<<__LINE__<<#expr;return 1;} } while(false)
int main(int argc,char **argv){
    QCoreApplication app(argc,argv);
    StatusTelemetry s;
    CHECK(s.keys().size()>1000 && s.data().isEmpty());
    mavlink_message_t m{};
    mavlink_scaled_imu2_t imu{};imu.xacc=-123;imu.zacc=1000;imu.temperature=2450;
    mavlink_msg_scaled_imu2_encode(42,1,&m,&imu);s.accept(m,100);
    CHECK(s.data().value("scaled_imu2.xacc").toString()=="-123 mG");
    CHECK(s.data().value("scaled_imu2.zacc").toString()=="1000 mG");
    mavlink_distance_sensor_t d{};d.id=2;d.current_distance=250;d.min_distance=10;d.max_distance=600;
    mavlink_msg_distance_sensor_encode(42,1,&m,&d);s.accept(m,200);
    d.id=3;d.current_distance=125;mavlink_msg_distance_sensor_encode(42,1,&m,&d);s.accept(m,300);
    CHECK(s.data().value("distance_sensor[2].current_distance").toString()=="250 cm");
    CHECK(s.data().value("distance_sensor[3].current_distance").toString()=="125 cm");
    CHECK(s.keys().contains("distance_sensor[3].current_distance"));
    mavlink_esc_telemetry_1_to_4_t esc{};esc.rpm[2]=5230;esc.voltage[0]=1680;
    mavlink_msg_esc_telemetry_1_to_4_encode(42,1,&m,&esc);s.accept(m,400);
    CHECK(s.data().value("esc_telemetry_1_to_4.rpm[2]").toString()=="5230 rpm");
    CHECK(s.data().value("esc_telemetry_1_to_4.voltage[0]").toString()=="1680 cV");
    mavlink_autopilot_version_t v{};v.uid=UINT64_C(1234567890123456789);
    mavlink_msg_autopilot_version_encode(42,1,&m,&v);s.accept(m,500);
    CHECK(s.data().value("autopilot_version.uid").toString()=="1234567890123456789");
    mavlink_named_value_float_t named{};std::memcpy(named.name,"EKF3_SRC",8);named.value=3;
    mavlink_msg_named_value_float_encode(42,1,&m,&named);s.accept(m,600);
    CHECK(s.data().value("named_value_float[EKF3_SRC].value").toString()=="3");
    // MAVLink2 can trim a final scalar even in its middle. Ensure stale/checksum bytes are ignored.
    mavlink_scaled_pressure2_t pressure{};pressure.temperature=1;
    mavlink_msg_scaled_pressure2_encode(42,1,&m,&pressure);
    CHECK(m.len<MAVLINK_MSG_ID_SCALED_PRESSURE2_LEN);
    std::memset(_MAV_PAYLOAD_NON_CONST(&m)+m.len,0xAA,MAVLINK_MSG_ID_SCALED_PRESSURE2_LEN-m.len);
    s.accept(m,700);
    CHECK(s.data().value("scaled_pressure2.temperature").toString()=="1 cdegC");
    // Extensions are unavailable on V1, not fabricated zeros.
    auto *channel=mavlink_get_channel_status(MAVLINK_COMM_0);channel->flags|=MAVLINK_STATUS_FLAG_OUT_MAVLINK1;
    mavlink_msg_scaled_pressure2_encode(42,1,&m,&pressure);s.accept(m,800);
    CHECK(!s.data().contains("scaled_pressure2.temperature_press_diff"));
    channel->flags&=~MAVLINK_STATUS_FLAG_OUT_MAVLINK1;
    s.expire(8000);
    CHECK(!s.data().contains("scaled_imu2.xacc") && s.keys().contains("distance_sensor[3].current_distance"));
    CHECK(s.data().contains("autopilot_version.uid"));
    s.reset();CHECK(s.data().isEmpty()&&!s.keys().contains("distance_sensor[3].current_distance"));
    qInfo()<<"Status decoding, instances, arrays, V1/V2 truncation and expiry OK";
    return 0;
}
